import asyncio
import json

import serial
from fastapi import APIRouter, HTTPException
from pydantic import BaseModel, field_validator

# Rangos validos de la nRF24L01+ (RF24 library): 125 canales, 4 niveles
# de potencia y 3 tasas de datos; el firmware valida lo mismo de su lado.
MIN_CHANNEL = 0
MAX_CHANNEL = 125
POWER_LEVELS = ("min", "low", "high", "max")
DATA_RATES = ("250k", "1m", "2m")

# Tiempo maximo de espera por la respuesta del modulo, igual que en send.
REPLY_TIMEOUT_S = 2


def create_radio_router(serial_link, reader, serial_transaction):
    router = APIRouter()
    # el lock lo crea create_app y lo comparten send y radio: ningun
    # comando puede intercalarse en el puerto serial

    class RadioConfig(BaseModel):
        ch: int
        pa: str
        dr: str

        @field_validator("ch")
        @classmethod
        def in_channel_range(cls, value):
            if not MIN_CHANNEL <= value <= MAX_CHANNEL:
                raise ValueError(
                    f"ch must be between {MIN_CHANNEL} and {MAX_CHANNEL}"
                )
            return value

        @field_validator("pa")
        @classmethod
        def is_a_power_level(cls, value):
            if value not in POWER_LEVELS:
                raise ValueError(
                    f"pa must be one of {', '.join(POWER_LEVELS)}"
                )
            return value

        @field_validator("dr")
        @classmethod
        def is_a_data_rate(cls, value):
            if value not in DATA_RATES:
                raise ValueError(
                    f"dr must be one of {', '.join(DATA_RATES)}"
                )
            return value

    # Rangos de FHSS: semilla LFSR de 16 bits (0 es estado muerto), M
    # canales dentro de los 125 del nRF24L01+ y T_hop en ms con un piso
    # que evita saltos mas rapidos que el ciclo de recepcion.
    MIN_SEED = 1
    MAX_SEED = 65535
    MIN_HOP_CHANNELS = 2
    MIN_HOP_INTERVAL_MS = 20
    MAX_HOP_INTERVAL_MS = 10000

    class FhssConfig(BaseModel):
        seed: int | None = None
        m: int | None = None
        thop: int | None = None
        mode: str | None = None

        @field_validator("mode")
        @classmethod
        def is_a_mode(cls, value):
            if value is None:
                return value
            if value not in ("on", "off"):
                raise ValueError("mode must be on or off")
            return value

        @field_validator("seed")
        @classmethod
        def in_seed_range(cls, value):
            if value is None:
                return value
            if not MIN_SEED <= value <= MAX_SEED:
                raise ValueError(
                    f"seed must be between {MIN_SEED} and {MAX_SEED}"
                )
            return value

        @field_validator("m")
        @classmethod
        def in_channel_count_range(cls, value):
            if value is None:
                return value
            if not MIN_HOP_CHANNELS <= value <= MAX_CHANNEL:
                raise ValueError(
                    f"m must be between {MIN_HOP_CHANNELS} and {MAX_CHANNEL}"
                )
            return value

        @field_validator("thop")
        @classmethod
        def in_hop_interval_range(cls, value):
            if value is None:
                return value
            if not MIN_HOP_INTERVAL_MS <= value <= MAX_HOP_INTERVAL_MS:
                raise ValueError(
                    "thop must be between "
                    f"{MIN_HOP_INTERVAL_MS} and {MAX_HOP_INTERVAL_MS} ms"
                )
            return value

    async def transact(write_payload):
        """Escribe un comando y devuelve su linea de respuesta (o None)."""
        loop = asyncio.get_running_loop()
        try:
            async with serial_transaction:
                reader.expect_reply()
                await loop.run_in_executor(None, serial_link.write_line, write_payload)
                return await loop.run_in_executor(
                    None, reader.wait_reply, REPLY_TIMEOUT_S
                )
        except serial.SerialException as error:
            reader.cancel_expect()  # el write fallo: no dejar la cola armada
            raise HTTPException(status_code=503, detail=f"Serial error: {error}")

    def reply_or_raise(response_line, expected_type=None):
        if response_line is None:
            raise HTTPException(
                status_code=504, detail="Module did not respond in time"
            )
        try:
            reply = json.loads(response_line)
        except ValueError:
            raise HTTPException(
                status_code=502, detail="Module sent an invalid response"
            )
        if expected_type is not None and reply.get("t") != expected_type:
            # una linea espontanea del modulo (ej. stats) puede
            # interponerse en la transaccion: no es la respuesta buscada
            raise HTTPException(
                status_code=502, detail="Module sent an invalid response"
            )
        return reply

    @router.get("/api/radio/config")
    async def get_radio_config():
        reply = reply_or_raise(await transact('{"t":"config"}'), "config")
        return {key: value for key, value in reply.items() if key != "t"}

    @router.post("/api/radio/config")
    async def set_radio_config(config: RadioConfig):
        payload = json.dumps(
            {"t": "config", "ch": config.ch, "pa": config.pa, "dr": config.dr},
            separators=(",", ":"),
        )
        reply = reply_or_raise(await transact(payload))
        if reply.get("t") != "ok":
            message = "Module rejected the configuration"
            module_detail = reply.get("detail")
            if module_detail:
                message += f": {module_detail}"
            raise HTTPException(status_code=502, detail=message)
        return {"status": "ok"}

    @router.get("/api/fhss/config")
    async def get_fhss_config():
        reply = reply_or_raise(await transact('{"t":"fhss"}'), "fhss")
        return {key: value for key, value in reply.items() if key != "t"}

    @router.post("/api/fhss/config")
    async def set_fhss_config(config: FhssConfig):
        payload = json.dumps(
            {key: value for key, value in {
                "t": "fhss",
                "seed": config.seed,
                "m": config.m,
                "thop": config.thop,
                "mode": config.mode,
            }.items() if value is not None},
            separators=(",", ":"),
        )
        reply = reply_or_raise(await transact(payload))
        if reply.get("t") != "ok":
            message = "Module rejected the FHSS configuration"
            module_detail = reply.get("detail")
            if module_detail:
                message += f": {module_detail}"
            raise HTTPException(status_code=502, detail=message)
        return {"status": "ok"}

    return router

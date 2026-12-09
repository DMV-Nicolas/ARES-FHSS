import asyncio
import json

import serial
from fastapi import APIRouter, HTTPException
from pydantic import BaseModel, field_validator

# Trama de 16 bytes: 5 de encabezado dejan 11 para el texto (en bytes).
MAX_TEXT_BYTES = 11

# Tiempo maximo de espera por la respuesta del modulo. El lector de fondo
# es quien lee el puerto; aqui solo se espera en su cola de respuestas.
REPLY_TIMEOUT_S = 2


class SendRequest(BaseModel):
    text: str

    @field_validator("text")
    @classmethod
    def fits_in_frame(cls, value):
        if '"' in value or "\\" in value:
            raise ValueError(
                "text must not contain quotes or backslashes "
                "(the module's text parser would corrupt it)"
            )
        if len(value.encode("utf-8")) > MAX_TEXT_BYTES:
            raise ValueError(
                f"text must fit in {MAX_TEXT_BYTES} bytes (UTF-8)"
            )
        return value


def create_send_router(serial_link, reader, broadcast):
    router = APIRouter()
    serial_transaction = asyncio.Lock()

    @router.post("/api/send")
    async def send(request: SendRequest):
        loop = asyncio.get_running_loop()
        try:
            async with serial_transaction:
                reader.expect_reply()
                await loop.run_in_executor(
                    None, serial_link.write_line,
                    json.dumps(
                        {"t": "tx", "text": request.text},
                        ensure_ascii=False,
                        separators=(",", ":"),
                    ),
                )
                response_line = await loop.run_in_executor(
                    None, reader.wait_reply, REPLY_TIMEOUT_S
                )
        except serial.SerialException as error:
            reader.cancel_expect()  # el write fallo: no dejar la cola armada
            raise HTTPException(status_code=503, detail=f"Serial error: {error}")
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
        if reply.get("t") != "ok":
            message = "Module rejected the transmission"
            module_detail = reply.get("detail")
            if module_detail:
                message += f": {module_detail}"
            raise HTTPException(status_code=502, detail=message)
        await broadcast({"t": "send_status", "status": "ok"})
        return {"status": "ok"}

    return router

import asyncio
import json

import serial
from fastapi import APIRouter, HTTPException

# Tiempo maximo de espera por la respuesta del modulo, igual que en
# send y radio.
REPLY_TIMEOUT_S = 2


def create_metrics_router(serial_link, reader, serial_transaction):
    router = APIRouter()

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

    @router.get("/api/stats")
    async def get_stats():
        response_line = await transact('{"t":"stats"}')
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
        if reply.get("t") != "stats":
            raise HTTPException(
                status_code=502, detail="Module sent an invalid response"
            )
        return {key: value for key, value in reply.items() if key != "t"}

    return router

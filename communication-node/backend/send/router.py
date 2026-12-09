import json

from fastapi import APIRouter, HTTPException
from pydantic import BaseModel, Field, field_validator

# Trama de 16 bytes: 5 de encabezado dejan 11 para el texto (en bytes).
MAX_TEXT_BYTES = 11


class SendRequest(BaseModel):
    text: str = Field(min_length=1)

    @field_validator("text")
    @classmethod
    def fits_in_frame(cls, value):
        if any(ord(c) < 0x20 for c in value):
            # json.dumps los escaparia y el parser naive del firmware
            # los transmitiria literales: corrupcion o 502 confuso
            raise ValueError("text must not contain control characters")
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


def create_send_router(broadcast, transact):
    router = APIRouter()

    @router.post("/api/send")
    async def send(request: SendRequest):
        response_line = await transact(
            {"t": "tx", "text": request.text}, expected_types=("ok", "error")
        )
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

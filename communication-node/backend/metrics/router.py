import json

from fastapi import APIRouter, HTTPException
from pydantic import BaseModel


def create_metrics_router(transact):
    router = APIRouter()

    @router.get("/api/stats")
    async def get_stats():
        response_line = await transact(
            {"t": "stats"}, expected_types=("stats", "error")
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
        if reply.get("t") != "stats":
            raise HTTPException(
                status_code=502, detail="Module sent an invalid response"
            )
        # el id es del eco de la transaccion, no es un contador
        return {
            key: value
            for key, value in reply.items()
            if key not in ("t", "id")
        }

    class PrbsRequest(BaseModel):
        on: bool

    @router.post("/api/prbs")
    async def set_prbs(request: PrbsRequest):
        response_line = await transact(
            {"t": "prbs", "on": 1 if request.on else 0},
            expected_types=("ok", "error"),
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
            message = "Module rejected the PRBS mode"
            module_detail = reply.get("detail")
            if module_detail:
                message += f": {module_detail}"
            raise HTTPException(status_code=502, detail=message)
        return {"status": "ok"}

    @router.post("/api/reset")
    async def reset_counters():
        response_line = await transact(
            {"t": "reset"}, expected_types=("ok", "error")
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
            message = "Module rejected the reset"
            module_detail = reply.get("detail")
            if module_detail:
                message += f": {module_detail}"
            raise HTTPException(status_code=502, detail=message)
        return {"status": "ok"}

    return router

import asyncio
from asyncio import get_running_loop, run_coroutine_threadsafe, wait_for as asyncio_wait_for
from contextlib import asynccontextmanager
from datetime import datetime
from pathlib import Path

from fastapi import FastAPI, WebSocket
from fastapi.responses import FileResponse

from metrics.router import create_metrics_router
from radio.router import create_radio_router
from send.router import create_send_router
from serial_reader import SerialReader
from serial_transaction import create_serial_transact

WEB_DIR = Path(__file__).parent / "web"


def create_app(serial_link):
    connections = set()

    async def broadcast(message):
        for connection in list(connections):
            try:
                # un cliente colgado no debe bloquear el resto ni el request
                await asyncio_wait_for(connection.send_json(message), 1.0)
            except Exception:
                connections.discard(connection)

    @asynccontextmanager
    async def lifespan(_app):
        loop_holder["loop"] = get_running_loop()
        reader.start()
        yield
        reader.stop()

    def on_rx(message):
        # la hora de llegada la agrega el backend, no el modulo
        incoming = dict(message)
        incoming["received_at"] = datetime.now().isoformat(timespec="seconds")
        run_coroutine_threadsafe(broadcast(incoming), loop_holder["loop"])

    def on_stats(message):
        # contadores del modulo: salen tal cual por el websocket
        run_coroutine_threadsafe(broadcast(message), loop_holder["loop"])

    def on_hop(message):
        # canal de salto del modulo: sale tal cual por el websocket
        run_coroutine_threadsafe(broadcast(message), loop_holder["loop"])

    def on_spec(message):
        # fila del espectro: sale tal cual por el websocket
        run_coroutine_threadsafe(broadcast(message), loop_holder["loop"])

    loop_holder = {"loop": None}
    reader = SerialReader(serial_link, on_rx=on_rx, on_stats=on_stats, on_hop=on_hop, on_spec=on_spec)
    # lock compartido por todos los endpoints que hablan por serial
    serial_transaction = asyncio.Lock()

    app = FastAPI(lifespan=lifespan)

    @app.get("/")
    def index():
        return FileResponse(WEB_DIR / "index.html")

    # una sola transaccion serial compartida: ningun comando puede
    # intercalarse en el puerto ni quedarse con la respuesta de otro
    transact = create_serial_transact(serial_link, reader, serial_transaction)

    app.include_router(create_send_router(broadcast, transact))
    app.include_router(create_radio_router(transact))
    app.include_router(create_metrics_router(transact))

    @app.websocket("/ws")
    async def websocket_endpoint(websocket: WebSocket):
        await websocket.accept()
        connections.add(websocket)
        try:
            while True:
                message = await websocket.receive()
                if message["type"] == "websocket.disconnect":
                    break
        finally:
            connections.discard(websocket)

    return app

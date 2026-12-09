from pathlib import Path

from fastapi import FastAPI, WebSocket
from fastapi.responses import FileResponse

from send.router import create_send_router

WEB_DIR = Path(__file__).parent / "web"


def create_app(serial_link):
    app = FastAPI()

    @app.get("/")
    def index():
        return FileResponse(WEB_DIR / "index.html")
    connections = set()

    async def broadcast(message):
        for connection in list(connections):
            try:
                await connection.send_json(message)
            except Exception:
                connections.discard(connection)

    app.include_router(create_send_router(serial_link, broadcast))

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

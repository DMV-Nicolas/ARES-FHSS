import threading
import time

from fastapi.testclient import TestClient

from app import create_app


def test_websocket_broadcasts_hop_channel_updates():
    release = threading.Event()

    class FakeLink:
        def __init__(self):
            self.sent = False

        def read_line(self):
            # el modulo anuncia cada cambio de canal (story #10)
            if release.is_set() and not self.sent:
                self.sent = True
                return '{"t":"hop","ch":90}'
            time.sleep(0.01)
            return None

    with TestClient(create_app(FakeLink())) as client:
        with client.websocket_connect("/ws") as ws:
            result = {}
            receiver = threading.Thread(
                target=lambda: result.setdefault("message", ws.receive_json()),
                daemon=True,
            )
            receiver.start()
            release.set()
            receiver.join(2)

    assert "message" in result, "no hop update arrived over the websocket"
    assert result["message"] == {"t": "hop", "ch": 90}


def test_websocket_broadcasts_module_stats():
    release = threading.Event()

    class FakeLink:
        def __init__(self):
            self.sent = False

        def read_line(self):
            # el modulo emite contadores espontaneos tras cada tx/rx
            if release.is_set() and not self.sent:
                self.sent = True
                return '{"t":"stats","tx":3,"rx":5,"lost":1}'
            time.sleep(0.01)
            return None

    with TestClient(create_app(FakeLink())) as client:
        with client.websocket_connect("/ws") as ws:
            result = {}
            receiver = threading.Thread(
                target=lambda: result.setdefault("message", ws.receive_json()),
                daemon=True,
            )
            receiver.start()
            release.set()
            receiver.join(2)

    assert "message" in result, "no stats arrived over the websocket"
    assert result["message"] == {"t": "stats", "tx": 3, "rx": 5, "lost": 1}


def test_websocket_notifies_incoming_message_with_text_seq_and_time():
    release = threading.Event()

    class FakeLink:
        def __init__(self):
            self.sent = False

        def read_line(self):
            # la trama entra por radio despues de que la web ya esta abierta
            if release.is_set() and not self.sent:
                self.sent = True
                return '{"t":"rx","text":"hola","seq":7}'
            time.sleep(0.01)
            return None

    with TestClient(create_app(FakeLink())) as client:
        with client.websocket_connect("/ws") as ws:
            result = {}
            receiver = threading.Thread(
                target=lambda: result.setdefault("message", ws.receive_json()),
                daemon=True,
            )
            receiver.start()
            release.set()
            receiver.join(2)

    assert "message" in result, "no incoming message arrived over the websocket"
    message = result["message"]
    # del criterio: texto, numero de secuencia y hora de llegada
    assert message["t"] == "rx"
    assert message["text"] == "hola"
    assert message["seq"] == 7
    assert message["received_at"]  # hora la agrega el backend, no el modulo

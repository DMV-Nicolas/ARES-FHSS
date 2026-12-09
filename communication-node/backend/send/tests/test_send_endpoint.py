import json

import threading
import time

import httpx  # noqa: F401
from fastapi.testclient import TestClient

from app import create_app
from serial_link import SerialLink


class BlockingFakeSerial:
    def __init__(self, read_delay_s):
        self.read_delay_s = read_delay_s

    def write_line(self, line):
        pass

    def read_line(self):
        time.sleep(self.read_delay_s)
        return '{"t":"ok"}'


class TransactionFakeSerial:
    """Falla si un write ocurre mientras otro par write/read esta en curso."""

    def __init__(self):
        self.violations = []
        self.in_transaction = False

    def write_line(self, line):
        if self.in_transaction:
            self.violations.append(line)
        self.in_transaction = True

    def read_line(self):
        time.sleep(0.3)  # agranda la ventana de colision
        self.in_transaction = False
        return '{"t":"ok"}'


def test_concurrent_sends_do_not_interleave_frames_on_the_serial_port():
    serial = TransactionFakeSerial()
    with TestClient(create_app(serial)) as client:
        results = {}

        def send(label):
            results[label] = client.post(
                "/api/send", json={"text": f"msg{label}"}
            )

        threads = [threading.Thread(target=send, args=(i,)) for i in (1, 2)]
        for thread in threads:
            thread.start()
        for thread in threads:
            thread.join()

    assert serial.violations == []
    assert all(r.status_code == 200 for r in results.values())


def test_send_does_not_block_the_event_loop_while_waiting_for_the_module():
    serial = BlockingFakeSerial(read_delay_s=2.0)
    with TestClient(create_app(serial)) as client:  # un solo event loop
        sender = threading.Thread(
            target=lambda: client.post("/api/send", json={"text": "hola"})
        )
        sender.start()
        time.sleep(0.3)  # el envio ya esta esperando la respuesta del modulo

        start = time.monotonic()
        with client.websocket_connect("/ws"):
            handshake = time.monotonic() - start

        sender.join()
    assert handshake < 1.0


class FakeSerialLink:
    def __init__(self, responses=()):
        self.written = []
        self.responses = list(responses)

    def write_line(self, line):
        self.written.append(line)

    def read_line(self):
        if self.responses:
            return self.responses.pop(0)
        return None


def test_send_message_writes_json_frame_to_serial():
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    client = TestClient(create_app(serial))

    response = client.post("/api/send", json={"text": "hola"})

    assert response.status_code == 200
    # compact JSON, exactly as the firmware expects it (no spaces)
    assert serial.written == ['{"t":"tx","text":"hola"}']
    assert [json.loads(line) for line in serial.written] == [
        {"t": "tx", "text": "hola"}
    ]


def test_send_survives_a_websocket_client_that_breaks():
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    client = TestClient(create_app(serial))

    with client.websocket_connect("/ws") as ws:
        ws.send_bytes(b"\x00")  # frame binario: no es una sesión válida

        response = client.post("/api/send", json={"text": "hola"})
        assert response.status_code == 200


def test_send_times_out_when_module_does_not_reply():
    serial = FakeSerialLink()  # el módulo no responde nunca
    client = TestClient(create_app(serial))

    response = client.post("/api/send", json={"text": "hola"})

    assert response.status_code == 504
    assert response.json()["detail"] == "Module did not respond in time"


def test_send_reports_error_when_firmware_replies_error():
    serial = FakeSerialLink(responses=['{"t":"error"}'])
    client = TestClient(create_app(serial))

    response = client.post("/api/send", json={"text": "hola"})

    assert response.status_code == 502
    assert response.json()["detail"] == "Module rejected the transmission"


def test_send_includes_module_detail_in_the_error():
    serial = FakeSerialLink(
        responses=['{"t":"error","detail":"radio.write failed"}']
    )
    client = TestClient(create_app(serial))

    response = client.post("/api/send", json={"text": "hola"})

    assert response.status_code == 502
    assert (
        response.json()["detail"]
        == "Module rejected the transmission: radio.write failed"
    )


def test_send_reports_error_when_module_replies_garbage():
    serial = FakeSerialLink(responses=['not-json-at-all'])
    client = TestClient(create_app(serial))

    response = client.post("/api/send", json={"text": "hola"})

    assert response.status_code == 502
    assert response.json()["detail"] == "Module sent an invalid response"


def test_send_returns_clear_error_when_serial_is_unavailable():
    serial = SerialLink("/dev/no-such-serial-port")
    client = TestClient(create_app(serial))

    response = client.post("/api/send", json={"text": "hola"})

    assert response.status_code == 503
    assert response.json()["detail"].startswith("Serial error:")
    assert "/dev/no-such-serial-port" in response.json()["detail"]


def test_websocket_notifies_send_status():
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    client = TestClient(create_app(serial))

    with client.websocket_connect("/ws") as ws:
        response = client.post("/api/send", json={"text": "hola"})

        assert response.status_code == 200
        assert ws.receive_json() == {"t": "send_status", "status": "ok"}


def test_rejects_text_that_exceeds_the_frame_in_bytes():
    # 11 caracteres de 2 bytes UTF-8 = 22 bytes: no caben en la trama.
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    client = TestClient(create_app(serial))

    response = client.post("/api/send", json={"text": "ñ" * 11})

    assert response.status_code == 422


def test_rejects_text_that_does_not_fit_in_frame():
    # Trama de 16 bytes: 5 de encabezado (version, seq, sync_id, tipo, longitud)
    # dejan como maximo 11 caracteres de texto.
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    client = TestClient(create_app(serial))

    response = client.post("/api/send", json={"text": "a" * 12})

    assert response.status_code == 422
    response = client.post("/api/send", json={"text": "a" * 11})
    assert response.status_code == 200

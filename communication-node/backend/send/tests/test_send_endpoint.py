import json

import threading
import time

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
    """Falla si dos writes ocurren en paralelo: el lock del endpoint debe
    serializarlos. Cada tx recibe su propio ok por el puerto."""

    def __init__(self):
        self.violations = []
        self.in_write = False
        self.pending_replies = 0

    def write_line(self, line):
        if self.in_write:
            self.violations.append(line)
        self.in_write = True
        time.sleep(0.3)  # agranda la ventana para detectar paralelismo
        self.in_write = False
        self.pending_replies += 1

    def read_line(self):
        if self.pending_replies:
            self.pending_replies -= 1
            return '{"t":"ok"}'
        return None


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
    """Modela el modulo: no emite nada antes del primer tx, y cada
    respuesta suya corresponde a un tx recibido."""

    def __init__(self, responses=()):
        self.written = []
        self.responses = list(responses)
        self._written = threading.Event()

    def write_line(self, line):
        self.written.append(line)
        self._written.set()

    def read_line(self):
        if not self._written.is_set():
            return None  # el modulo no habla hasta recibir un comando
        if self.responses:
            return self.responses.pop(0)
        return None


def test_send_message_writes_json_frame_to_serial():
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    with TestClient(create_app(serial)) as client:  # el contexto arranca el reader
        response = client.post("/api/send", json={"text": "hola"})

        assert response.status_code == 200
        # compact JSON, exactly as the firmware expects it (no spaces)
        assert serial.written == ['{"t":"tx","text":"hola","id":1}']
        assert [json.loads(line) for line in serial.written] == [
            {"t": "tx", "text": "hola", "id": 1}
        ]


def test_send_survives_a_websocket_client_that_sends_binary():
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    with TestClient(create_app(serial)) as client:  # el contexto arranca el reader
        with client.websocket_connect("/ws") as ws:
            ws.send_bytes(b"\x00")  # frame binario: no es una sesión válida

            response = client.post("/api/send", json={"text": "hola"})
            assert response.status_code == 200


def test_send_times_out_when_module_does_not_reply():
    serial = FakeSerialLink()  # el módulo no responde nunca
    with TestClient(create_app(serial)) as client:  # el contexto arranca el reader
        response = client.post("/api/send", json={"text": "hola"})

        assert response.status_code == 504
        assert response.json()["detail"] == "Module did not respond in time"


def test_send_reports_error_when_firmware_replies_error():
    serial = FakeSerialLink(responses=['{"t":"error"}'])
    with TestClient(create_app(serial)) as client:  # el contexto arranca el reader
        response = client.post("/api/send", json={"text": "hola"})

        assert response.status_code == 502
        assert response.json()["detail"] == "Module rejected the transmission"


def test_late_reply_after_a_timeout_is_not_delivered_to_the_next_send():
    # criterio: si el tx#1 vence (504), su respuesta tardia no debe
    # hacerse pasar por la respuesta del tx#2
    class LateReplyFake:
        """El tx#1 nunca responde a tiempo; su "ok" tardio llega a los
        2.2s (ya en 504). El tx#2 recibe su propio error a los 2.6s."""

        def __init__(self):
            self.writes = 0
            self.first_write_at = None
            self.late_sent = False
            self.error_sent = False

        def write_line(self, line):
            self.writes += 1
            if self.first_write_at is None:
                self.first_write_at = time.monotonic()

        def read_line(self):
            if self.first_write_at is None:
                return None
            elapsed = time.monotonic() - self.first_write_at
            if elapsed >= 2.2 and not self.late_sent:
                self.late_sent = True
                return '{"t":"ok"}'
            if self.writes >= 2 and elapsed >= 2.6 and not self.error_sent:
                self.error_sent = True
                return '{"t":"error"}'
            return None

    serial = LateReplyFake()
    with TestClient(create_app(serial)) as client:
        first = client.post("/api/send", json={"text": "uno"})
        time.sleep(0.5)  # el "ok" tardio llega mientras nadie espera nada
        second = client.post("/api/send", json={"text": "dos"})

    assert first.status_code == 504
    # el tx#2 debe ver SU error, no el "ok" tardio del tx#1
    assert second.status_code == 502
    assert second.json()["detail"] == "Module rejected the transmission"


def test_send_includes_module_detail_in_the_error():
    serial = FakeSerialLink(
        responses=['{"t":"error","detail":"radio.write failed"}']
    )
    with TestClient(create_app(serial)) as client:  # el contexto arranca el reader
        response = client.post("/api/send", json={"text": "hola"})

        assert response.status_code == 502
        assert (
            response.json()["detail"]
            == "Module rejected the transmission: radio.write failed"
        )


def test_send_reports_error_when_module_replies_garbage():
    class GarbageAfterWriteFake:
        """El modulo emite basura recien despues de recibir el tx."""

        def __init__(self):
            self.written = threading.Event()

        def write_line(self, line):
            self.written.set()

        def read_line(self):
            if self.written.wait(2):
                return "not-json-at-all"
            return None

    serial = GarbageAfterWriteFake()
    with TestClient(create_app(serial)) as client:  # el contexto arranca el reader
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
    with TestClient(create_app(serial)) as client:  # el contexto arranca el reader
        with client.websocket_connect("/ws") as ws:
            response = client.post("/api/send", json={"text": "hola"})

            assert response.status_code == 200
            assert ws.receive_json() == {"t": "send_status", "status": "ok"}


def test_rejects_text_with_quote_or_backslash():
    # el parser naive del firmware trunca el texto en la primera comilla:
    # un texto con " o \ saldria corrupto con un ok falso, mejor no sale
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    with TestClient(create_app(serial)) as client:
        for bad_text in ['a"b', "a\\b"]:
            response = client.post("/api/send", json={"text": bad_text})
            assert response.status_code == 422, f"{bad_text!r} was accepted"


def test_rejects_text_with_control_characters():
    # json.dumps escapa los chars < 0x20 y el parser naive del firmware
    # los transmite literales: corrupcion con ok falso o 502 confuso
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    with TestClient(create_app(serial)) as client:
        for bad_text in ["a\nb", "a\tb", "a\x00b", "a\x1bb"]:
            response = client.post("/api/send", json={"text": bad_text})
            assert response.status_code == 422, f"{bad_text!r} was accepted"

    assert serial.written == []


def test_rejects_empty_text_without_touching_the_serial_port():
    # el firmware responde "missing text": es error de cliente (422
    # local), no un rechazo del modulo
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    with TestClient(create_app(serial)) as client:
        response = client.post("/api/send", json={"text": ""})

        assert response.status_code == 422

    assert serial.written == []


def test_rejects_text_that_exceeds_the_frame_in_bytes():
    # 11 caracteres de 2 bytes UTF-8 = 22 bytes: no caben en la trama.
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    client = TestClient(create_app(serial))

    response = client.post("/api/send", json={"text": "ñ" * 11})

    assert response.status_code == 422


def test_rejects_text_that_does_not_fit_in_frame():
    # Trama de 16 bytes: 5 de encabezado (version, seq, sync_id, tipo, longitud)
    # dejan como maximo 11 caracteres de texto.
    serial = FakeSerialLink(
        responses=['{"t":"ok"}', '{"t":"ok"}']  # una respuesta por tx
    )
    with TestClient(create_app(serial)) as client:  # el contexto arranca el reader
        response = client.post("/api/send", json={"text": "a" * 12})

        assert response.status_code == 422
        response = client.post("/api/send", json={"text": "a" * 11})
        assert response.status_code == 200

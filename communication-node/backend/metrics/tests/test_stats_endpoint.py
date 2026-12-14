import json

import threading

from fastapi.testclient import TestClient

from app import create_app


class FakeSerialLink:
    def __init__(self, responses=()):
        self.written = []
        self.responses = list(responses)
        self._written = threading.Event()

    def write_line(self, line):
        self.written.append(line)
        self._written.set()

    def read_line(self):
        # el modulo no habla hasta recibir un comando
        if not self._written.is_set():
            return None
        if self.responses:
            return self.responses.pop(0)
        return None


def test_get_stats_writes_stats_command_and_returns_module_counters():
    serial = FakeSerialLink(
        responses=['{"t":"stats","tx":12,"rx":10,"lost":2,"id":1}']
    )
    with TestClient(create_app(serial)) as client:
        response = client.get("/api/stats")

        assert response.status_code == 200
        assert response.json() == {"tx": 12, "rx": 10, "lost": 2}
        assert serial.written == ['{"t":"stats","id":1}']


def test_get_stats_passes_through_the_module_debug_counters():
    # raw/sync (CRC nativo apagado) y prbs (estado del benchmark) son
    # campos del firmware: el endpoint solo les quita t/id, nada mas
    serial = FakeSerialLink(
        responses=['{"t":"stats","tx":1,"rx":1,"lost":0,"raw":9,"sync":8,'
                   '"fix":0,"bits":176,"bad":0,"pbits":176,"perr":2,'
                   '"plost":0,"prbs":0,"id":1}']
    )
    with TestClient(create_app(serial)) as client:
        response = client.get("/api/stats")

        assert response.status_code == 200
        assert response.json() == {
            "tx": 1, "rx": 1, "lost": 0, "raw": 9, "sync": 8,
            "fix": 0, "bits": 176, "bad": 0,
            "pbits": 176, "perr": 2, "plost": 0, "prbs": 0,
        }


def test_get_stats_times_out_when_module_does_not_reply():
    serial = FakeSerialLink()  # el modulo no responde nunca
    with TestClient(create_app(serial)) as client:
        response = client.get("/api/stats")

        assert response.status_code == 504
        assert response.json()["detail"] == "Module did not respond in time"


def test_get_stats_reports_module_garbage():
    serial = FakeSerialLink(responses=["not-json-at-all"])
    with TestClient(create_app(serial)) as client:
        response = client.get("/api/stats")

        assert response.status_code == 502
        assert response.json()["detail"] == "Module sent an invalid response"


def test_get_stats_never_accepts_a_foreign_line_as_reply():
    # una respuesta de otro tipo no se entrega jamas como respuesta:
    # la transaccion expira y el operador reintenta
    serial = FakeSerialLink(responses=['{"t":"config","ch":76,"pa":"max","dr":"250k"}'])
    with TestClient(create_app(serial)) as client:
        response = client.get("/api/stats")

        assert response.status_code == 504
        assert response.json()["detail"] == "Module did not respond in time"


def test_get_stats_reports_serial_error():
    class DeadSerial:
        def write_line(self, line):
            import serial as pyserial

            raise pyserial.SerialException("boom")

        def read_line(self):
            return None

    with TestClient(create_app(DeadSerial())) as client:
        response = client.get("/api/stats")

        assert response.status_code == 503
        assert response.json()["detail"].startswith("Serial error:")

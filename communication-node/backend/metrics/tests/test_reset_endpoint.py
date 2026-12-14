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


def test_post_reset_writes_the_reset_command():
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    with TestClient(create_app(serial)) as client:
        response = client.post("/api/reset")

        assert response.status_code == 200
        assert response.json() == {"status": "ok"}
        assert serial.written == ['{"t":"reset","id":1}']


def test_post_reset_reports_module_error():
    serial = FakeSerialLink(responses=['{"t":"error","detail":"radio busy"}'])
    with TestClient(create_app(serial)) as client:
        response = client.post("/api/reset")

        assert response.status_code == 502
        assert response.json()["detail"] == "Module rejected the reset: radio busy"


def test_post_reset_times_out_when_module_does_not_reply():
    serial = FakeSerialLink()
    with TestClient(create_app(serial)) as client:
        response = client.post("/api/reset")

        assert response.status_code == 504

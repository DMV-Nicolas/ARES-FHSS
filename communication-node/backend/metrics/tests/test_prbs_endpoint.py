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


def test_post_prbs_on_writes_the_prbs_command():
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    with TestClient(create_app(serial)) as client:
        response = client.post("/api/prbs", json={"on": True})

        assert response.status_code == 200
        assert response.json() == {"status": "ok"}
        assert serial.written == ['{"t":"prbs","on":1,"id":1}']


def test_post_prbs_reports_module_error():
    serial = FakeSerialLink(responses=['{"t":"error","detail":"radio busy"}'])
    with TestClient(create_app(serial)) as client:
        response = client.post("/api/prbs", json={"on": True})

        assert response.status_code == 502
        assert (
            response.json()["detail"]
            == "Module rejected the PRBS mode: radio busy"
        )


def test_post_prbs_off_writes_the_off_command():
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    with TestClient(create_app(serial)) as client:
        response = client.post("/api/prbs", json={"on": False})

        assert response.status_code == 200
        assert serial.written == ['{"t":"prbs","on":0,"id":1}']

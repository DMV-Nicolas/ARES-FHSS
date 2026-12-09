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
        responses=['{"t":"stats","tx":12,"rx":10,"lost":2}']
    )
    with TestClient(create_app(serial)) as client:
        response = client.get("/api/stats")

        assert response.status_code == 200
        assert response.json() == {"tx": 12, "rx": 10, "lost": 2}
        assert serial.written == ['{"t":"stats"}']

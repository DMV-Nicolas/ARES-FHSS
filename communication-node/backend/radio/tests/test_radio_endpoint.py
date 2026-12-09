import json

import threading
import time

from fastapi.testclient import TestClient

from app import create_app


class FakeSerialLink:
    """Modela el modulo: no emite nada antes del primer comando, y cada
    respuesta suya corresponde a un comando recibido."""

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


class TransactionFakeSerial:
    """Falla si dos writes ocurren en paralelo: la exclusion debe ser
    compartida entre send y config. Cada comando recibe su propio ok."""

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


def test_post_fhss_config_writes_seed_m_and_thop_to_the_module():
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    with TestClient(create_app(serial)) as client:
        response = client.post(
            "/api/fhss/config",
            json={"seed": 1234, "m": 20, "thop": 250},
        )

        assert response.status_code == 200
        assert response.json() == {"status": "ok"}
        assert serial.written == ['{"t":"fhss","seed":1234,"m":20,"thop":250,"id":1}']


def test_get_fhss_config_returns_current_module_values():
    serial = FakeSerialLink(
        responses=['{"t":"fhss","seed":1234,"m":20,"thop":250,"id":1}']
    )
    with TestClient(create_app(serial)) as client:
        response = client.get("/api/fhss/config")

        assert response.status_code == 200
        assert response.json() == {"seed": 1234, "m": 20, "thop": 250}
        assert serial.written == ['{"t":"fhss","id":1}']


def test_post_spectrum_writes_on_flag_to_the_module():
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    with TestClient(create_app(serial)) as client:
        response = client.post("/api/spectrum", json={"on": True})

        assert response.status_code == 200
        assert response.json() == {"status": "ok"}
        assert serial.written == ['{"t":"spec","on":1,"id":1}']


def test_post_spectrum_reports_module_error():
    serial = FakeSerialLink(
        responses=['{"t":"error","detail":"spectrum mode active","id":1}']
    )
    with TestClient(create_app(serial)) as client:
        response = client.post("/api/spectrum", json={"on": False})

        assert response.status_code == 502
        assert "spectrum mode active" in response.json()["detail"]


def test_post_fhss_config_rejects_out_of_range_values_without_touching_serial():
    # el backend filtra antes del puerto: el modulo ni se entera
    serial = FakeSerialLink()
    with TestClient(create_app(serial)) as client:
        for bad_value in [
            {"seed": 0, "m": 20, "thop": 250},
            {"seed": 65536, "m": 20, "thop": 250},
            {"seed": 1234, "m": 1, "thop": 250},
            {"seed": 1234, "m": 126, "thop": 250},
            {"seed": 1234, "m": 20, "thop": 19},
            {"seed": 1234, "m": 20, "thop": 10001},
        ]:
            response = client.post("/api/fhss/config", json=bad_value)

            assert response.status_code == 422, f"{bad_value} was accepted"

    assert serial.written == []


def test_post_fhss_config_reports_module_error_and_detail():
    serial = FakeSerialLink(
        responses=['{"t":"error","detail":"seed out of range"}']
    )
    with TestClient(create_app(serial)) as client:
        response = client.post(
            "/api/fhss/config",
            json={"seed": 1234, "m": 20, "thop": 250},
        )

        assert response.status_code == 502
        assert (
            response.json()["detail"]
            == "Module rejected the FHSS configuration: seed out of range"
        )


def test_post_fhss_config_accepts_mode_and_writes_it():
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    with TestClient(create_app(serial)) as client:
        response = client.post(
            "/api/fhss/config",
            json={"seed": 1234, "m": 20, "thop": 250, "mode": "on"},
        )

        assert response.status_code == 200
        assert response.json() == {"status": "ok"}
        assert serial.written == [
            '{"t":"fhss","seed":1234,"m":20,"thop":250,"mode":"on","id":1}'
        ]


def test_post_fhss_config_accepts_mode_alone_for_switching_fhss_on_and_off():
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    with TestClient(create_app(serial)) as client:
        response = client.post("/api/fhss/config", json={"mode": "off"})

        assert response.status_code == 200
        assert response.json() == {"status": "ok"}
        assert serial.written == ['{"t":"fhss","mode":"off","id":1}']


def test_get_fhss_config_returns_mode_from_the_module():
    serial = FakeSerialLink(
        responses=['{"t":"fhss","seed":1234,"m":20,"thop":250,"mode":"on","id":1}']
    )
    with TestClient(create_app(serial)) as client:
        response = client.get("/api/fhss/config")

        assert response.status_code == 200
        assert response.json() == {
            "seed": 1234,
            "m": 20,
            "thop": 250,
            "mode": "on",
        }


def test_a_stats_line_interleaved_in_a_transaction_is_never_the_reply():
    # carrera: una stats espontanea puede interponerse en la transaccion;
    # con el filtro por tipo nunca se la entrega como respuesta: la
    # transaccion expira (504) y el operador reintenta
    serial = FakeSerialLink(responses=['{"t":"stats","tx":3,"rx":5,"lost":1}'])
    with TestClient(create_app(serial)) as client:
        response = client.get("/api/radio/config")

        assert response.status_code == 504
        assert response.json()["detail"] == "Module did not respond in time"


def test_a_stats_line_interleaved_in_an_fhss_read_is_never_the_reply():
    serial = FakeSerialLink(responses=['{"t":"stats","tx":3,"rx":5,"lost":1}'])
    with TestClient(create_app(serial)) as client:
        response = client.get("/api/fhss/config")

        assert response.status_code == 504
        assert response.json()["detail"] == "Module did not respond in time"


def test_a_stats_line_interleaved_in_a_config_write_is_never_the_reply():
    serial = FakeSerialLink(responses=['{"t":"stats","tx":3,"rx":5,"lost":1}'])
    with TestClient(create_app(serial)) as client:
        response = client.post(
            "/api/radio/config",
            json={"ch": 90, "pa": "low", "dr": "1m"},
        )

        assert response.status_code == 504
        assert response.json()["detail"] == "Module did not respond in time"


def test_post_fhss_rejects_partial_hop_parameters_without_touching_serial():
    # el firmware exige seed, m y thop juntos: el 422 es local
    serial = FakeSerialLink()
    with TestClient(create_app(serial)) as client:
        for bad_value in [{"m": 20}, {"seed": 1234}, {"thop": 250, "m": 20}]:
            response = client.post("/api/fhss/config", json=bad_value)

            assert response.status_code == 422, f"{bad_value} was accepted"

    assert serial.written == []


def test_post_fhss_rejects_an_unknown_mode():
    serial = FakeSerialLink()
    with TestClient(create_app(serial)) as client:
        response = client.post(
            "/api/fhss/config",
            json={"seed": 1234, "m": 20, "thop": 250, "mode": "banana"},
        )

        assert response.status_code == 422
        assert "mode must be on or off" in response.json()["detail"][0]["msg"]

    assert serial.written == []


def test_radio_config_reports_serial_error():
    class DeadSerial:
        def write_line(self, line):
            import serial as pyserial

            raise pyserial.SerialException("boom")

        def read_line(self):
            return None

    with TestClient(create_app(DeadSerial())) as client:
        response = client.post(
            "/api/radio/config",
            json={"ch": 90, "pa": "low", "dr": "1m"},
        )

        assert response.status_code == 503
        assert response.json()["detail"].startswith("Serial error:")


def test_radio_config_and_send_do_not_interleave_on_the_serial_port():
    serial = TransactionFakeSerial()
    with TestClient(create_app(serial)) as client:
        results = {}

        def transact(label):
            if label == "config":
                results[label] = client.post(
                    "/api/radio/config",
                    json={"ch": 90, "pa": "low", "dr": "1m"},
                )
            else:
                results[label] = client.post("/api/send", json={"text": "hola"})

        threads = [
            threading.Thread(target=transact, args=(label,))
            for label in ("config", "send")
        ]
        for thread in threads:
            thread.start()
        for thread in threads:
            thread.join()

    assert serial.violations == []
    assert all(r.status_code == 200 for r in results.values())


def test_post_radio_config_rejects_out_of_range_values_without_touching_serial():
    # el backend filtra antes del puerto: el modulo ni se entera
    serial = FakeSerialLink()
    with TestClient(create_app(serial)) as client:
        for bad_value in [
            {"ch": 126, "pa": "low", "dr": "1m"},
            {"ch": -1, "pa": "low", "dr": "1m"},
            {"ch": 90, "pa": "turbo", "dr": "1m"},
            {"ch": 90, "pa": "low", "dr": "10m"},
        ]:
            response = client.post("/api/radio/config", json=bad_value)

            assert response.status_code == 422, f"{bad_value} was accepted"

    assert serial.written == []


def test_post_radio_config_times_out_when_module_does_not_reply():
    serial = FakeSerialLink()  # el modulo no responde nunca
    with TestClient(create_app(serial)) as client:
        response = client.post(
            "/api/radio/config",
            json={"ch": 90, "pa": "low", "dr": "1m"},
        )

        assert response.status_code == 504
        assert response.json()["detail"] == "Module did not respond in time"


def test_post_radio_config_reports_module_error_and_detail():
    serial = FakeSerialLink(
        responses=['{"t":"error","detail":"pa level out of range"}']
    )
    with TestClient(create_app(serial)) as client:
        response = client.post(
            "/api/radio/config",
            json={"ch": 90, "pa": "low", "dr": "1m"},
        )

        assert response.status_code == 502
        assert (
            response.json()["detail"]
            == "Module rejected the configuration: pa level out of range"
        )


def test_post_radio_config_writes_all_three_parameters():
    serial = FakeSerialLink(responses=['{"t":"ok"}'])
    with TestClient(create_app(serial)) as client:
        response = client.post(
            "/api/radio/config",
            json={"ch": 90, "pa": "low", "dr": "1m"},
        )

        assert response.status_code == 200
        assert response.json() == {"status": "ok"}
        # compact JSON, exactamente la linea que el firmware debe parsear
        assert serial.written == ['{"t":"config","ch":90,"pa":"low","dr":"1m","id":1}']


def test_get_radio_config_writes_config_command_and_returns_module_values():
    serial = FakeSerialLink(
        responses=['{"t":"config","ch":76,"pa":"max","dr":"250k"}']
    )
    with TestClient(create_app(serial)) as client:
        response = client.get("/api/radio/config")

        assert response.status_code == 200
        assert response.json() == {"ch": 76, "pa": "max", "dr": "250k"}
        assert serial.written == ['{"t":"config","id":1}']
        assert [json.loads(line) for line in serial.written] == [{"t": "config", "id": 1}]

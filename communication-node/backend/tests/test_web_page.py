from fastapi.testclient import TestClient

from app import create_app


class FakeSerialLink:
    def write_line(self, line):
        pass

    def read_line(self):
        return '{"t":"ok"}'


def test_root_serves_the_web_page():
    client = TestClient(create_app(FakeSerialLink()))

    response = client.get("/")

    assert response.status_code == 200
    assert "text/html" in response.headers["content-type"]
    assert 'id="text"' in response.text
    assert 'id="send"' in response.text
    assert 'id="status"' in response.text


def test_web_page_shows_the_radio_section_with_three_controls_and_apply_button():
    client = TestClient(create_app(FakeSerialLink()))

    response = client.get("/")

    assert response.status_code == 200
    assert 'id="radio-ch"' in response.text
    assert 'id="radio-pa"' in response.text
    assert 'id="radio-dr"' in response.text
    assert 'id="radio-apply"' in response.text
    # la web pide la configuracion vigente del modulo al abrirse
    assert "/api/radio/config" in response.text


def test_web_page_has_an_fhss_section_with_seed_m_thop_and_apply_button():
    client = TestClient(create_app(FakeSerialLink()))

    response = client.get("/")

    assert response.status_code == 200
    assert 'id="fhss-seed"' in response.text
    assert 'id="fhss-m"' in response.text
    assert 'id="fhss-thop"' in response.text
    assert 'id="fhss-apply"' in response.text
    # la web pide la config FHSS vigente del modulo al abrirse
    assert "/api/fhss/config" in response.text


def test_web_page_fhss_section_has_a_mode_switch():
    client = TestClient(create_app(FakeSerialLink()))

    response = client.get("/")

    assert response.status_code == 200
    assert 'id="fhss-mode"' in response.text
    # canal fijo y salto como opciones del selector
    assert 'value="off"' in response.text
    assert 'value="on"' in response.text


def test_web_page_shows_a_live_stats_panel_with_pdr():
    client = TestClient(create_app(FakeSerialLink()))

    response = client.get("/")

    assert response.status_code == 200
    assert 'id="stats-tx"' in response.text
    assert 'id="stats-rx"' in response.text
    assert 'id="stats-lost"' in response.text
    assert 'id="stats-pdr"' in response.text
    # el panel arranca con el estado del modulo y se refresca en vivo
    assert "/api/stats" in response.text


def test_web_page_has_an_incoming_messages_list():
    client = TestClient(create_app(FakeSerialLink()))

    response = client.get("/")

    assert response.status_code == 200
    assert 'id="inbox"' in response.text

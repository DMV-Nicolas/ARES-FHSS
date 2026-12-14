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


def test_web_page_dashboard_shows_ber_throughput_and_hop_channel():
    client = TestClient(create_app(FakeSerialLink()))

    response = client.get("/")

    assert response.status_code == 200
    assert 'id="stats-ber"' in response.text
    assert 'id="stats-ber-prbs"' in response.text
    assert 'id="stats-bad"' in response.text
    assert 'id="stats-throughput"' in response.text
    assert 'id="hop-channel"' in response.text


def test_web_page_has_a_theory_section_with_calculators():
    client = TestClient(create_app(FakeSerialLink()))

    response = client.get("/")

    assert response.status_code == 200
    # Shannon-Hartley
    assert 'id="th-sh-b"' in response.text
    assert 'id="th-sh-snr"' in response.text
    assert 'id="th-sh-out"' in response.text
    # ganancia de procesamiento Gp = 10 log10(M)
    assert 'id="th-gp-m"' in response.text
    assert 'id="th-gp-out"' in response.text
    # probabilidad de colision Pcol = 1/M
    assert 'id="th-pc-m"' in response.text
    assert 'id="th-pc-out"' in response.text


def test_web_page_keeps_a_message_history_in_local_storage():
    client = TestClient(create_app(FakeSerialLink()))

    response = client.get("/")

    assert response.status_code == 200
    assert 'id="history-list"' in response.text
    assert 'id="history-clear"' in response.text
    # el historial sobrevive la recarga de la pagina
    assert "localStorage" in response.text


def test_web_page_has_a_prbs_benchmark_toggle():
    client = TestClient(create_app(FakeSerialLink()))

    response = client.get("/")

    assert response.status_code == 200
    assert 'id="prbs-toggle"' in response.text
    # el toggle llama al endpoint del benchmark
    assert "/api/prbs" in response.text


def test_web_page_has_a_message_benchmark_toggle():
    client = TestClient(create_app(FakeSerialLink()))

    response = client.get("/")

    assert response.status_code == 200
    assert 'id="bench-toggle"' in response.text
    # la inundacion de mensajes reutiliza el endpoint de envio
    assert 'id="bench-label"' in response.text
    assert "/api/send" in response.text


def test_web_page_config_modal_has_a_defaults_button():
    client = TestClient(create_app(FakeSerialLink()))

    response = client.get("/")

    assert response.status_code == 200
    assert 'id="defaults-apply"' in response.text
    # restaura la config de fabrica y limpia los contadores del modulo
    assert "/api/reset" in response.text


def test_bench_retry_heuristic_matches_the_firmware_rejections():
    # la heuristica del benchmark decide reintentar segun substrings del
    # detail del modulo: si el firmware cambia esos strings, el flood
    # muere en el primer rechazo de timing sin que ningun test avise
    firmware = open(
        "../trx_node/trx_node.ino", encoding="utf-8"
    ).read()
    assert "already waiting for the rendezvous" in firmware
    assert "still waiting for its hop" in firmware
    web = open("web/index.html", encoding="utf-8").read()
    assert 'detail.includes("rendezvous")' in web
    assert 'detail.includes("hop")' in web


def test_web_page_has_an_incoming_messages_list():
    client = TestClient(create_app(FakeSerialLink()))

    response = client.get("/")

    assert response.status_code == 200
    assert 'id="inbox"' in response.text

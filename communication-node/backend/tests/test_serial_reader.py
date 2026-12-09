import threading
import time

from serial_reader import SerialReader


def test_reader_notifies_unsolicited_rx_lines():
    received = []
    done = threading.Event()

    def on_rx(message):
        received.append(message)
        done.set()

    class FakeLink:
        def read_line(self):
            # simula el puerto: mientras hay datos devuelve la linea,
            # despues queda en None hasta que llegue algo nuevo
            if not done.is_set():
                return '{"t":"rx","text":"hola","seq":7}'
            return None

    reader = SerialReader(FakeLink(), on_rx=on_rx)
    reader.start()
    try:
        assert done.wait(2), "the reader never notified the rx line"
    finally:
        reader.stop()

    assert received == [{"t": "rx", "text": "hola", "seq": 7}]


def test_stats_lines_reach_the_on_stats_callback():
    received = []
    done = threading.Event()

    def on_stats(message):
        received.append(message)
        done.set()

    class FakeLink:
        def read_line(self):
            if not done.is_set():
                return '{"t":"stats","tx":3,"rx":5,"lost":1}'
            return None

    reader = SerialReader(FakeLink(), on_rx=lambda m: None, on_stats=on_stats)
    reader.start()
    try:
        assert done.wait(2), "the reader never notified the stats line"
    finally:
        reader.stop()

    assert received == [{"t": "stats", "tx": 3, "rx": 5, "lost": 1}]


def test_stats_reply_is_delivered_to_a_pending_transaction():
    # el GET de stats arma la transaccion: la stats que responde el
    # modulo es la respuesta del endpoint, no un evento del websocket
    pending = ['{"t":"stats","tx":3,"rx":5,"lost":1}']
    notified = []

    def on_stats(message):
        notified.append(message)

    class FakeLink:
        def read_line(self):
            if pending:
                return pending.pop(0)
            return None

    reader = SerialReader(FakeLink(), on_rx=lambda m: None, on_stats=on_stats)
    reader.expect_reply()  # el endpoint arma la expectativa antes
    reader.start()
    reply = reader.wait_reply(timeout=2)
    reader.stop()

    assert reply == '{"t":"stats","tx":3,"rx":5,"lost":1}'
    assert notified == []


def test_stats_after_the_reply_goes_to_the_event_not_the_queue():
    # el tx imprime "ok" y despues "stats": si la stats quedara encolada
    # como respuesta, la proxima transaccion la drenaria en silencio y el
    # websocket nunca veria el refresco
    pending = ['{"t":"ok"}', '{"t":"stats","tx":1,"rx":2,"lost":0}']
    notified = []
    seen = threading.Event()

    def on_stats(message):
        notified.append(message)
        seen.set()

    class FakeLink:
        def read_line(self):
            if pending:
                return pending.pop(0)
            return None

    reader = SerialReader(FakeLink(), on_rx=lambda m: None, on_stats=on_stats)
    reader.expect_reply()
    reader.start()
    try:
        reply = reader.wait_reply(timeout=2)
        assert seen.wait(2), "the stats line never reached the event"
    finally:
        reader.stop()

    assert reply == '{"t":"ok"}'
    assert notified == [{"t": "stats", "tx": 1, "rx": 2, "lost": 0}]


def test_hop_lines_go_to_the_on_hop_callback_even_during_a_transaction():
    # "hop" nunca es respuesta de un comando: aunque haya una
    # transaccion esperando, siempre es un evento del tablero
    pending = ['{"t":"hop","ch":90}']
    notified = []
    seen = threading.Event()

    def on_hop(message):
        notified.append(message)
        seen.set()

    class FakeLink:
        def read_line(self):
            if pending:
                return pending.pop(0)
            return None

    reader = SerialReader(FakeLink(), on_rx=lambda m: None, on_hop=on_hop)
    reader.expect_reply()  # transaccion armada igual
    reader.start()
    try:
        assert seen.wait(2), "the hop line never reached the callback"
    finally:
        reader.stop()

    assert notified == [{"t": "hop", "ch": 90}]


def test_spec_lines_go_to_the_on_spec_callback():
    pending = ['{"t":"spec","row":"0001ff00000000000000000000"}']
    notified = []
    seen = threading.Event()

    def on_spec(message):
        notified.append(message)
        seen.set()

    class FakeLink:
        def read_line(self):
            if pending:
                return pending.pop(0)
            return None

    reader = SerialReader(FakeLink(), on_rx=lambda m: None, on_spec=on_spec)
    reader.start()
    try:
        assert seen.wait(2), "the spec line never reached the callback"
    finally:
        reader.stop()

    assert notified == [{"t": "spec", "row": "0001ff00000000000000000000"}]


def test_reply_with_matching_id_and_type_is_delivered():
    class FakeLink:
        def read_line(self):
            return '{"t":"ok","id":7}'

    reader = SerialReader(FakeLink(), on_rx=lambda m: None)
    reader.expect_reply(expected_types=("ok", "error"), transaction_id=7)
    reader.start()
    try:
        reply = reader.wait_reply(timeout=2)
    finally:
        reader.stop()

    assert reply == '{"t":"ok","id":7}'


def test_reply_with_a_stale_id_is_never_the_next_transaction_reply():
    # la respuesta tardia de una transaccion expirada trae el id viejo:
    # el lector la descarta aunque el tipo matchee (cierre del TOCTOU)
    notified = []

    class FakeLink:
        def read_line(self):
            return '{"t":"ok","id":1}'

    reader = SerialReader(FakeLink(), on_rx=lambda m: None)
    reader.expect_reply(expected_types=("ok", "error"), transaction_id=2)
    reader.start()
    try:
        reply = reader.wait_reply(timeout=0.3)
    finally:
        reader.stop()

    assert reply is None
    assert notified == []


def test_a_line_of_the_wrong_type_is_never_a_reply():
    # una stats espontanea durante un tx no se come el "ok" del modulo:
    # va al evento, y la transaccion sigue esperando su respuesta real
    stats_seen = threading.Event()
    notified = []

    def on_stats(message):
        notified.append(message)
        stats_seen.set()

    class FakeLink:
        def __init__(self):
            self.lines = ['{"t":"stats","tx":1,"rx":1,"lost":0}', '{"t":"ok","id":3}']

        def read_line(self):
            if self.lines:
                return self.lines.pop(0)
            return None

    reader = SerialReader(FakeLink(), on_rx=lambda m: None, on_stats=on_stats)
    reader.expect_reply(expected_types=("ok", "error"), transaction_id=3)
    reader.start()
    try:
        reply = reader.wait_reply(timeout=2)
        assert stats_seen.wait(2), "the stats line never reached the event"
    finally:
        reader.stop()

    assert reply == '{"t":"ok","id":3}'
    assert notified == [{"t": "stats", "tx": 1, "rx": 1, "lost": 0}]


def test_reader_skips_unexpected_lines_and_delivers_the_next_reply():
    # criterio #2: mientras el endpoint espera su "ok" pueden llegar
    # lineas entrantes ("rx"); el endpoint igual recibe su respuesta
    pending = ['{"t":"rx","text":"hola","seq":7}', '{"t":"ok"}']
    notified = []

    def on_rx(message):
        notified.append(message)

    class FakeLink:
        def read_line(self):
            if pending:
                return pending.pop(0)
            return None

    reader = SerialReader(FakeLink(), on_rx=on_rx)
    reader.expect_reply()  # el endpoint arma la expectativa antes del tx
    reader.start()
    reply = reader.wait_reply(timeout=2)
    reader.stop()

    # el valor esperado viene del criterio: la respuesta del tx es "ok",
    # y el rx que se interpuso no se pierde, se notifica igual
    assert reply == '{"t":"ok"}'
    assert notified == [{"t": "rx", "text": "hola", "seq": 7}]


def test_reader_ignores_non_json_lines():
    # el modulo imprime texto plano al arrancar (banner, "ready, ..."):
    # no es protocolo; sin transaccion esperando, no es nada
    banner_read = threading.Event()
    expecting = threading.Event()
    notified = []

    def on_rx(message):
        notified.append(message)

    class FakeLink:
        def read_line(self):
            if not banner_read.is_set():
                banner_read.set()
                return "=== trx_node ==="
            if expecting.is_set():
                return '{"t":"ok"}'
            return None

    reader = SerialReader(FakeLink(), on_rx=on_rx)
    reader.start()
    try:
        # el banner se lee antes de armar la expectativa: se ignora
        assert banner_read.wait(2), "the banner was never read"
        reader.expect_reply()
        expecting.set()
        reply = reader.wait_reply(timeout=2)
    finally:
        reader.stop()

    assert reply == '{"t":"ok"}'
    assert notified == []


def test_reader_survives_lines_that_are_json_but_not_objects():
    # '"123"', '123', '[]' parsean como JSON pero no son mensajes: el
    # lector no puede morir por ellos (matarian toda la recepcion)
    notified = []
    done = threading.Event()

    def on_rx(message):
        notified.append(message)
        done.set()

    class FakeLink:
        def __init__(self):
            self.lines = ["123", '"plain string"', "[]", '{"t":"rx","text":"hola","seq":7}']

        def read_line(self):
            if self.lines:
                return self.lines.pop(0)
            return None

    reader = SerialReader(FakeLink(), on_rx=on_rx)
    reader.start()
    try:
        assert done.wait(2), "the reader died on a non-object JSON line"
    finally:
        reader.stop()

    assert notified == [{"t": "rx", "text": "hola", "seq": 7}]


def test_cancel_expect_stops_treating_noise_as_reply():
    # si el write fallo (503), la expectativa quedo armada: el ruido que
    # llego mientras tanto no debe quedar esperando como respuesta
    noise_gate = threading.Event()
    noise_read = threading.Event()

    class FakeLink:
        def read_line(self):
            if noise_gate.is_set() and not noise_read.is_set():
                noise_read.set()
                return "=== trx_node ==="
            return None

    reader = SerialReader(FakeLink(), on_rx=lambda message: None)
    reader.start()
    try:
        reader.expect_reply()   # el write fallo: quedo armado
        noise_gate.set()        # llega ruido mientras sigue armado
        assert noise_read.wait(2), "the noise line was never read"
        time.sleep(0.1)         # margen para que el ruido quede encolado
        reader.cancel_expect()  # el router desarma en el camino del 503

        assert reader.wait_reply(timeout=0.1) is None, (
            "the noise survived cancel_expect and would be the next reply"
        )
    finally:
        reader.stop()


def test_stop_without_start_does_not_crash():
    reader = SerialReader(object(), on_rx=lambda message: None)

    reader.stop()  # no debe lanzar AttributeError sobre un hilo None

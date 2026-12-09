"""Background reader of the serial port (story #2; stats #7; hop #10).

Runs in its own thread and continuously polls the serial link. Unsolicited
lines (rx, hop, stats with no transaction waiting) go to their callbacks and
are broadcast over the WebSocket by the app. Replies are matched by BOTH the
reply types the transaction declared and the transaction id the module
echoes: a line of the wrong type or with a stale id is never delivered as a
reply, no matter the timing, so the late reply of a timed-out transaction
cannot impersonate the next one and a spontaneous stats line cannot swallow
the module's real "ok". Id-less replies (a module or fake without the field)
keep the legacy acceptance. Non-JSON noise is a reply only while a
transaction's reply slot is still unclaimed (the module banners on reset).
"""

import json
import queue
import threading


class SerialReader:
    POLL_INTERVAL_S = 0.05
    STOP_JOIN_TIMEOUT_S = 3  # a blocked read_line can take up to 2s

    def __init__(self, serial_link, on_rx, on_stats=None, on_hop=None, on_spec=None):
        self._link = serial_link
        self._on_rx = on_rx
        self._on_stats = on_stats
        self._on_hop = on_hop
        self._on_spec = on_spec
        self._thread = None
        self._stopping = threading.Event()
        self._replies = queue.Queue()
        # el armado de la expectativa y el reclamo de la respuesta son
        # dos pasos que deben verse atomicamente para el lector
        self._reply_lock = threading.Lock()
        self._expecting_reply = False
        self._reply_claimed = False
        self._expected_types = None
        self._transaction_id = None

    def expect_reply(self, expected_types=None, transaction_id=None):
        """Arms the reply slot for the upcoming transaction.

        Only a line whose type is in `expected_types` and whose echoed id
        matches `transaction_id` (id-less replies are accepted) may claim
        the slot. The drain and the arm happen under the same lock the
        reader claims with, so a stale reply can never slip in afterwards.
        """
        with self._reply_lock:
            self._drain_replies()
            self._expecting_reply = True
            self._reply_claimed = False
            self._expected_types = expected_types
            self._transaction_id = transaction_id

    def cancel_expect(self):
        """Disarms after a failed write or when the transaction ends."""
        with self._reply_lock:
            self._expecting_reply = False
            self._reply_claimed = False
            self._drain_replies()

    def wait_reply(self, timeout):
        """Next expected reply line, or None if it does not arrive in time."""
        try:
            return self._replies.get(timeout=timeout)
        except queue.Empty:
            return None
        finally:
            with self._reply_lock:
                self._expecting_reply = False
                self._reply_claimed = False

    def start(self):
        self._stopping.clear()
        self._thread = threading.Thread(target=self._run, daemon=True)
        self._thread.start()

    def stop(self):
        self._stopping.set()
        if self._thread is not None:
            self._thread.join(timeout=self.STOP_JOIN_TIMEOUT_S)

    def _run(self):
        while not self._stopping.is_set():
            try:
                line = self._link.read_line()
                if line is None:
                    self._stopping.wait(self.POLL_INTERVAL_S)
                    continue
                self._handle(line)
            except Exception:
                # a bad line, a dead port or a failing callback must not
                # kill the reader: it would silence reception forever
                self._stopping.wait(self.POLL_INTERVAL_S)

    def _handle(self, line):
        try:
            message = json.loads(line)
        except ValueError:
            # banner u otra linea no-JSON: es respuesta solo si el lugar
            # de la primera respuesta sigue libre (respuesta invalida)
            self._try_deliver(line, None, {})
            return
        if not isinstance(message, dict):
            return
        kind = message.get("t")
        if kind == "rx":
            self._on_rx(message)
            return
        if kind == "hop":
            if self._on_hop:
                self._on_hop(message)
            return
        if kind == "spec":
            if self._on_spec:
                self._on_spec(message)
            return
        if kind == "stats":
            self._handle_stats(line, message)
            return
        self._try_deliver(line, kind, message)

    def _handle_stats(self, line, message):
        with self._reply_lock:
            matches = (
                self._expecting_reply
                and not self._reply_claimed
                and (self._expected_types is None or "stats" in self._expected_types)
                and self._id_matches(message)
            )
            if matches:
                self._reply_claimed = True
                self._replies.put(line)
                return
        if self._on_stats:
            self._on_stats(message)

    def _try_deliver(self, line, kind, message):
        """Claims the reply slot for a candidate line, if it matches.

        A line of the wrong type or with a stale id is not a reply: it is
        discarded (it belongs to a dead transaction or is unknown noise).
        """
        with self._reply_lock:
            matches = (
                self._expecting_reply
                and not self._reply_claimed
                and (kind is None or self._expected_types is None or kind in self._expected_types)
                and self._id_matches(message)
            )
            if matches:
                self._reply_claimed = True
                self._replies.put(line)

    def _id_matches(self, message):
        echoed = message.get("id")
        return echoed is None or echoed == self._transaction_id

    def _drain_replies(self):
        while True:
            try:
                self._replies.get_nowait()
            except queue.Empty:
                return

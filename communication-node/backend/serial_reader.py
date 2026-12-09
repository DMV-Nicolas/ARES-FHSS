"""Background reader of the serial port (story #2).

Runs in its own thread and continuously polls the serial link. Lines that
are unsolicited incoming messages ("rx") are handed to the on_rx callback;
they will be broadcast over the WebSocket by the app. Expected replies
("ok"/"error", plus non-JSON noise while a transaction is pending) are put
in a reply queue that the send endpoint consumes via wait_reply.
"""

import json
import queue
import threading


class SerialReader:
    POLL_INTERVAL_S = 0.05
    STOP_JOIN_TIMEOUT_S = 3  # a blocked read_line can take up to 2s

    def __init__(self, serial_link, on_rx):
        self._link = serial_link
        self._on_rx = on_rx
        self._thread = None
        self._stopping = threading.Event()
        self._replies = queue.Queue()
        self._expecting_reply = False

    def expect_reply(self):
        """Arm the reply queue for an upcoming tx.

        Stale replies queued before this point (e.g. the late reply of a
        previous timed-out transaction) are dropped: they must never be
        delivered as the reply of the next send.
        """
        self._drain_replies()
        self._expecting_reply = True

    def cancel_expect(self):
        """Disarm after a failed write: junk read meanwhile is dropped."""
        self._expecting_reply = False
        self._drain_replies()

    def wait_reply(self, timeout):
        """Next expected reply line, or None if it does not arrive in time."""
        try:
            return self._replies.get(timeout=timeout)
        except queue.Empty:
            return None
        finally:
            self._expecting_reply = False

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
            # banner u otra linea no-JSON: solo es una respuesta si
            # hay una transaccion esperando (respuesta invalida)
            if self._expecting_reply:
                self._replies.put(line)
            return
        if not isinstance(message, dict):
            return
        if message.get("t") == "rx":
            self._on_rx(message)
        elif self._expecting_reply:
            self._replies.put(line)

    def _drain_replies(self):
        while True:
            try:
                self._replies.get_nowait()
            except queue.Empty:
                return

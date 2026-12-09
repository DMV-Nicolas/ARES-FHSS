"""Serial link with the ESP32 module: one JSON line per message.

Contract: every write_line of a command is followed by exactly one reply
line. Story #2 moved the reading to SerialReader, which sorts the
expected replies from the unsolicited "rx" lines; send code only writes
and waits on the reader's reply queue.
"""

import serial
import threading


class SerialLink:
    READ_TIMEOUT_S = 2

    def __init__(self, device, baud_rate=115200):
        self.device = device
        self.baud_rate = baud_rate
        self._port = None
        self._open_lock = threading.Lock()  # reader y write corren en hilos

    def write_line(self, line):
        self._ensure_open()
        try:
            self._port.write((line + "\n").encode())
        except serial.SerialException:
            self._port = None  # dead port: force reopen on next use
            raise

    def read_line(self):
        self._ensure_open()
        try:
            data = self._port.read_until(b"\n")
        except serial.SerialException:
            self._port = None  # dead port: force reopen on next use
            raise
        # a partial line (timeout without \n) is not a reply: discard it
        if not data or not data.endswith(b"\n"):
            return None
        return data.decode(errors="replace").strip() or None

    def _ensure_open(self):
        # doble chequeo: el hilo del reader y el del write pueden llegar
        # aqui a la vez tras un puerto muerto
        if self._port is None or not self._port.is_open:
            with self._open_lock:
                if self._port is None or not self._port.is_open:
                    self._port = serial.Serial(
                        self.device, self.baud_rate, timeout=self.READ_TIMEOUT_S
                    )

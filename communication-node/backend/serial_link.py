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
        port = self._ensure_open()
        try:
            port.write((line + "\n").encode())
        except serial.SerialException:
            self._discard_port(port)  # dead port: force reopen on next use
            raise

    def read_line(self):
        port = self._ensure_open()
        try:
            data = port.read_until(b"\n")
        except serial.SerialException:
            self._discard_port(port)  # dead port: force reopen on next use
            raise
        # a partial line (timeout without \n) is not a reply: discard it
        if not data or not data.endswith(b"\n"):
            return None
        return data.decode(errors="replace").strip() or None

    def _ensure_open(self):
        # doble chequeo: el hilo del reader y el del write pueden llegar
        # aqui a la vez tras un puerto muerto; la primera lectura se hace
        # sobre una copia local para que el chequeo sea atomico
        port = self._port
        if port is None or not port.is_open:
            with self._open_lock:
                port = self._port
                if port is None or not port.is_open:
                    port = serial.Serial(
                        self.device, self.baud_rate, timeout=self.READ_TIMEOUT_S
                    )
                    self._port = port
        return port

    def _discard_port(self, port):
        try:
            port.close()  # el fd viejo no queda a cargo del GC
        except Exception:
            pass
        self._port = None

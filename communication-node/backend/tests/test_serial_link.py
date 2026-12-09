import os
import pty

import pytest
import serial

from serial_link import SerialLink


def test_serial_link_discards_a_truncated_line_without_newline():
    class StubPort:
        is_open = True

        def read_until(self, separator):
            return b'"t":"ok"'  # sin \\n: linea truncada por el timeout

    link = SerialLink("/dev/whatever")
    link._port = StubPort()

    assert link.read_line() is None


def test_serial_link_reopens_the_port_after_a_failure():
    master_fd, slave_fd = pty.openpty()
    link = SerialLink(os.ttyname(slave_fd))

    class DeadPort:
        is_open = True

        def write(self, data):
            raise serial.SerialException("port gone")

    link._port = DeadPort()  # simula un puerto que muere a mitad de sesion

    with pytest.raises(serial.SerialException):
        link.write_line('{"t":"tx","text":"hola"}')

    # la siguiente llamada debe reabrir el dispositivo real, no seguir muerta
    link.write_line('{"t":"tx","text":"hola"}')
    assert b'"t":"tx"' in os.read(master_fd, 100)

import argparse

import uvicorn

from app import create_app
from serial_link import SerialLink


def run(argv=None):
    parser = argparse.ArgumentParser(
        description="Backend of one transceiver node"
    )
    parser.add_argument(
        "--serial-device",
        required=True,
        help="Serial port of the ESP32 module (e.g. /dev/ttyUSB0)",
    )
    parser.add_argument(
        "--web-port",
        type=int,
        default=8000,
        help="TCP port to serve the web interface",
    )
    parser.add_argument(
        "--host",
        default="127.0.0.1",
        help="Interface to bind the web server to",
    )
    args = parser.parse_args(argv)

    app = create_app(SerialLink(args.serial_device))
    uvicorn.run(app, host=args.host, port=args.web_port)


if __name__ == "__main__":
    run()

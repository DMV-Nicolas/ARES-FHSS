import uvicorn

import main


def test_two_instances_configured_by_cli_arguments(monkeypatch):
    serial_devices = []
    web_ports = []

    def fake_serial_link(device):
        serial_devices.append(device)
        return object()

    def fake_uvicorn_run(app, host, port):
        web_ports.append(port)
        hosts.append(host)

    hosts = []

    monkeypatch.setattr(main, "SerialLink", fake_serial_link)
    monkeypatch.setattr(uvicorn, "run", fake_uvicorn_run)

    main.run(["--serial-device", "/dev/ttyUSB0", "--web-port", "8001", "--host", "0.0.0.0"])
    main.run(["--serial-device", "/dev/ttyUSB1"])  # sin --web-port ni --host

    assert serial_devices == ["/dev/ttyUSB0", "/dev/ttyUSB1"]
    assert web_ports == [8001, 8000]  # default del puerto web
    assert hosts == ["0.0.0.0", "127.0.0.1"]  # default localhost

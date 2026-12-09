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


def test_web_page_has_an_incoming_messages_list():
    client = TestClient(create_app(FakeSerialLink()))

    response = client.get("/")

    assert response.status_code == 200
    assert 'id="inbox"' in response.text

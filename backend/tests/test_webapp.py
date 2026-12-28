from fastapi.testclient import TestClient

from main import create_app


def test_web_app_and_api_share_one_address(tmp_path):
    with TestClient(create_app(tmp_path / "db")) as api:
        assert api.get("/app", follow_redirects=False).headers["location"].endswith("/app/")
        page = api.get("/app/")
        assert page.status_code == 200
        assert page.headers["content-type"].startswith("text/html")
        assert api.get("/health").json() == {"mqtt_subscribed": False}
        assert api.get("/boxes/p11-box-demo/history").json()["count"] == 0


def test_backend_source_is_not_served(tmp_path):
    with TestClient(create_app(tmp_path / "db")) as api:
        for path in ("/app/main.py", "/app/../main.py", "/app/%2e%2e/main.py", "/app/..%2fmain.py"):
            assert api.get(path).status_code == 404


def test_bare_address_opens_the_web_app(tmp_path):
    with TestClient(create_app(tmp_path / "db")) as api:
        response = api.get("/", follow_redirects=False)
    assert (response.status_code, response.headers["location"]) == (307, "/app/")

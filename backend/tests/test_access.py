from fastapi.testclient import TestClient
import pytest

from main import create_app

PAGES = ("/app/", "/dashboard/", "/boxes/p11-box-demo/latest", "/boxes/p11-box-demo/history", "/docs", "/openapi.json")


def test_password_protects_everything_except_health(tmp_path):
    with TestClient(create_app(tmp_path / "db", access_password="gizli-şifre")) as api:
        for page in PAGES:
            assert api.get(page).status_code == 401
            assert api.get(page, auth=("p11", "wrong")).status_code == 401
        assert api.get("/app/").headers["www-authenticate"].startswith("Basic")
        assert api.post("/boxes/p11-box-demo/advice/refresh").status_code == 401
        assert api.get("/health").status_code == 200
        auth = ("p11", "gizli-şifre".encode())
        assert api.get("/app/", auth=auth).status_code == 200
        assert api.get("/boxes/p11-box-demo/history", auth=auth).json()["count"] == 0


@pytest.mark.parametrize("header", ["", "Basic", "Basic %%%", "Basic /w==", "Bearer gizli", "Basic cDEx"])
def test_broken_login_headers_are_refused(tmp_path, header):
    with TestClient(create_app(tmp_path / "db", access_password="gizli")) as api:
        assert api.get("/app/", headers={"Authorization": header}).status_code == 401


def test_without_password_the_backend_stays_open(tmp_path):
    with TestClient(create_app(tmp_path / "db")) as api:
        for page in ("/app/", "/dashboard/"):
            answer = api.get(page)
            assert answer.status_code == 200
            assert answer.headers["cache-control"] == "no-cache"

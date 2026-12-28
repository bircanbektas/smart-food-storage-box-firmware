from datetime import datetime, timedelta, timezone
import json
from pathlib import Path
import sqlite3

from fastapi.testclient import TestClient
import httpx
import pytest

from gemini import AiUnavailable, GeminiClient
from main import create_app
from observations import MAX_COMPARISONS_PER_DAY, read_comparison


START = datetime(2026, 12, 28, 9, 0, tzinfo=timezone.utc)
DEVICE = "p11-box-local-demo"
BOX = f"/boxes/{DEVICE}"
BASE = json.loads((Path(__file__).resolve().parents[1] / "examples/local-reading.json").read_text())
FIRST, SECOND = (b"\xff\xd8\xff" + name for name in (b"first", b"second"))
JPEG = {"Content-Type": "image/jpeg"}


class Ai:
    def __init__(self):
        self.answer = '{"change": "possible", "description": "The skin has a few brown spots."}'
        self.images = []
        self.during = lambda: None

    def __call__(self, instructions, prompt, images=()):
        if not images:
            return "Everything is fine. Keep the lid closed."
        self.images.append(images)
        self.during()
        if isinstance(self.answer, Exception):
            raise self.answer
        return self.answer


class Box:
    def __init__(self, path, ai=None):
        self.clock = START
        self.ai = ai
        self.app = create_app(path, now=lambda: self.clock, ask_ai=ai)

    def reading(self, temperature):
        message = {**BASE, "sample_age_ms": 0, "temperature_c": temperature, "humidity_rh": 60.0}
        assert self.app.state.telemetry.ingest(f"p11/box/{DEVICE}/telemetry", json.dumps(message).encode())

    def add(self, name, **more):
        response = self.api.post(f"{BOX}/items", json={"name": name, **more})
        assert response.status_code == 201
        return response.json()["id"]

    def get(self):
        return {row["item"]["id"]: row for row in self.api.get(f"{BOX}/freshness").json()["items"]}


@pytest.fixture
def box(tmp_path):
    box = Box(tmp_path / "db", Ai())
    with TestClient(box.app) as box.api:
        yield box


def test_every_item_gets_its_own_estimate(box):
    assert box.api.get(f"{BOX}/freshness").json() == {
        "device_id": DEVICE, "items": [],
        "disclaimer": "An estimate from dates, storage and photos. It is not a food-safety check."}
    chicken = box.add("Tavuk")
    box.reading(20.0)
    for _ in range(5):
        box.clock += timedelta(minutes=30)
        box.reading(20.0)
    milk = box.add("Süt", label_date="2027-01-05")
    found = box.get()
    assert list(found) == [milk, chicken]               # newest first, like the item list
    assert (found[chicken]["state"], found[chicken]["reasons"][0]) == (
        "check_now", "Was outside 0 to 8 °C for 2 h 30 min")
    assert (found[milk]["state"], found[milk]["reasons"]) == ("on_track", ["8 days left until the date on the package"])
    assert found[chicken]["source"] == "USDA FoodKeeper" and found[milk]["source"] is None


def test_works_before_the_first_reading(box):
    box.add("Apple")
    assert [row["state"] for row in box.get().values()] == ["on_track"]


def test_dates_can_be_added_changed_and_cleared(box):
    item = box.add("Yogurt")
    url = f"{BOX}/items/{item}/dates"
    assert box.api.post(url, json={"label_date": "2026-12-27", "opened_on": None}).json()["label_date"] == "2026-12-27"
    assert box.get()[item]["state"] == "check_now"
    assert box.api.post(url, json={"label_date": None, "opened_on": "2026-12-28"}).status_code == 200
    assert box.get()[item]["state"] == "on_track"
    for bad in ({}, {"label_date": "28.12.2026", "opened_on": None}, {"label_date": None, "opened_on": None, "x": 1}):
        assert box.api.post(url, json=bad).status_code == 422
    assert box.api.post(f"{BOX}/items/999/dates", json={"label_date": None, "opened_on": None}).status_code == 404


def test_own_check(box):
    item = box.add("Apple")
    url = f"{BOX}/items/{item}/check"
    assert box.api.post(url, json={"result": "changed"}).status_code == 204
    assert (box.get()[item]["state"], box.get()[item]["check"]) == ("check_now", "changed")
    assert box.api.post(url, json={"result": "normal"}).status_code == 204
    assert box.get()[item]["state"] == "on_track" and box.get()[item]["checked_at"] == "2026-12-28T09:00:00Z"
    assert box.api.post(url, json={"result": "fresh"}).status_code == 422
    assert box.api.post(f"/boxes/other/items/{item}/check", json={"result": "normal"}).status_code == 404


def test_photos_are_compared_with_the_first_one(box):
    item = box.add("Banana")
    url = f"{BOX}/items/{item}/photo"
    assert box.api.post(url, content=FIRST, headers=JPEG).status_code == 204
    row = box.get()[item]
    assert box.ai.images == [] and row["first_photo"]["change"] is None and row["latest_photo"] is None
    box.clock += timedelta(days=1)
    assert box.api.post(url, content=SECOND, headers=JPEG).status_code == 204
    assert box.ai.images == [(FIRST, SECOND)]
    row = box.get()[item]
    assert row["latest_photo"] == {"taken_at": "2026-12-29T09:00:00Z", "change": "possible",
                                   "description": "The skin has a few brown spots."}
    assert (row["state"], row["reasons"][0]) == ("check_soon", "The photo may show a change")
    for kind, image in (("first", FIRST), ("latest", SECOND)):
        response = box.api.get(f"{url}/{kind}")
        assert (response.content, response.headers["content-type"], response.headers["cache-control"]) == (
            image, "image/jpeg", "no-store")
    assert box.api.get(f"/boxes/other/items/{item}/photo/first").status_code == 404


@pytest.mark.parametrize("image, status", [
    (b"", 415), (b"<svg onload=alert(1)>", 415), (b"\x89PNG", 415), (FIRST + b"x" * 1_000_000, 413)])
def test_only_small_jpeg_files_are_accepted(box, image, status):
    item = box.add("Banana")
    assert box.api.post(f"{BOX}/items/{item}/photo", content=image, headers=JPEG).status_code == status
    assert box.get()[item]["first_photo"] is None


@pytest.mark.parametrize("answer", [
    AiUnavailable("HTTP 429"), "no JSON", '{"change": "spoiled", "description": "x"}', '{"change": "none"}', "[]"])
def test_a_failed_comparison_keeps_the_result_before(box, answer):
    item = box.add("Banana")
    url = f"{BOX}/items/{item}/photo"
    for image in (FIRST, SECOND):
        box.api.post(url, content=image, headers=JPEG)
    before = box.get()
    box.ai.answer = answer
    assert box.api.post(url, content=FIRST, headers=JPEG).status_code == 503
    assert box.get() == before


def test_photos_are_deleted_with_the_item(box, tmp_path):
    item = box.add("Banana")
    url = f"{BOX}/items/{item}/photo"
    box.api.post(url, content=FIRST, headers=JPEG)
    # The item leaves the box while the AI is still comparing.
    box.ai.during = lambda: box.api.post(f"{BOX}/items/{item}/remove")
    box.api.post(url, content=SECOND, headers=JPEG)
    with sqlite3.connect(tmp_path / "db") as db:
        assert db.execute("SELECT COUNT(*) FROM item_photos").fetchone() == (0,)
    assert box.api.get(f"{url}/first").status_code == 404


def test_comparisons_are_limited_per_day(box):
    item = box.add("Banana")
    url = f"{BOX}/items/{item}/photo"
    codes = [box.api.post(url, content=FIRST, headers=JPEG).status_code for _ in range(MAX_COMPARISONS_PER_DAY + 2)]
    assert codes == [204] * (MAX_COMPARISONS_PER_DAY + 1) + [429]
    box.clock += timedelta(days=1, minutes=1)
    assert box.api.post(url, content=FIRST, headers=JPEG).status_code == 204


@pytest.mark.parametrize("answer, expected", [
    ('```json\n{"change": "none", "description": "No visible difference."}\n```', ("none", "No visible difference.")),
    ('{"change": "clear", "description": "The food is rotten and unsafe to eat."}',
     ("clear", "The AI saw a difference. Please look at the food yourself.")),
    ('{"change": "none", "description": "It still looks fresh."}', ("none", "No clear difference is visible.")),
])
def test_the_photo_answer_never_judges_the_food(answer, expected):
    assert read_comparison(answer) == expected


def test_photos_need_the_password_and_the_same_site(tmp_path):
    with TestClient(create_app(tmp_path / "db", access_password="test-only")) as api:
        assert api.get(f"{BOX}/freshness").status_code == 401
        assert api.post(f"{BOX}/items/1/photo", content=FIRST).status_code == 401
        assert api.post(f"{BOX}/items/1/photo", content=FIRST, auth=("", "test-only"),
                        headers={"Sec-Fetch-Site": "cross-site"}).status_code == 403


def test_a_database_from_the_version_before_is_upgraded(tmp_path):
    with sqlite3.connect(tmp_path / "db") as db:
        db.execute("CREATE TABLE stored_items (id INTEGER PRIMARY KEY AUTOINCREMENT, device_id TEXT NOT NULL, "
                   "name TEXT NOT NULL, quantity_g REAL, added_at TEXT NOT NULL, removed_at TEXT)")
        db.execute("INSERT INTO stored_items (device_id, name, added_at) VALUES (?, 'Elma', ?)", (DEVICE, START.isoformat()))
    box = Box(tmp_path / "db", Ai())
    with TestClient(box.app) as box.api:
        assert box.get()[1]["state"] == "on_track"
    with sqlite3.connect(tmp_path / "db") as db:        # the version before can still write
        db.execute("INSERT INTO stored_items (device_id, name, quantity_g, added_at) VALUES (?, 'Süt', NULL, ?)",
                   (DEVICE, START.isoformat()))


def test_gemini_gets_the_photos_as_jpeg():
    sent = []

    def handler(request):
        sent.append(json.loads(request.content))
        return httpx.Response(200, json={"status": "completed", "steps": [
            {"type": "model_output", "content": [{"type": "text", "text": "ok"}]}]})

    client = GeminiClient("test-only", transport=httpx.MockTransport(handler))
    client("rules", "text")
    client("rules", "text", images=(FIRST,))
    assert sent[0]["input"] == "text"
    assert sent[1]["input"] == [{"type": "text", "text": "text"},
                                {"type": "image", "mime_type": "image/jpeg", "data": "/9j/Zmlyc3Q="}]
    assert sent[1]["store"] is False

from datetime import datetime, timedelta, timezone
import json
from pathlib import Path

import pytest
from fastapi.testclient import TestClient

from main import create_app


START = datetime(2026, 12, 28, 12, 0, tzinfo=timezone.utc)
DEVICE = "p11-box-local-demo"
URL = f"/boxes/{DEVICE}/conditions"
BASE = json.loads((Path(__file__).resolve().parents[1] / "examples/local-reading.json").read_text())


class Box:
    def __init__(self, path):
        self.clock = START
        self.app = create_app(path, now=lambda: self.clock)

    def reading(self, temperature, **changes):
        message = {**BASE, "sample_age_ms": 0, "temperature_c": temperature, "humidity_rh": 60.0, "alarm_mask": 0, **changes}
        assert self.app.state.telemetry.ingest(f"p11/box/{DEVICE}/telemetry", json.dumps(message).encode())

    def readings(self, *temperatures, minutes=30):
        """One now, then one after every step."""
        for i, temperature in enumerate(temperatures):
            if i:
                self.clock += timedelta(minutes=minutes)
            self.reading(temperature, sequence=i)

    def add(self, name="Milk"):
        assert self.api.post(f"/boxes/{DEVICE}/items", json={"name": name}).status_code == 201

    def get(self):
        body = self.api.get(URL).json()
        return body["state"], body["reason"], body["outside_minutes"]


@pytest.fixture
def box(tmp_path):
    box = Box(tmp_path / "db")
    with TestClient(box.app) as box.api:
        yield box


def test_no_item_or_no_reading_says_nothing(box):
    box.reading(5.0)
    assert box.get() == (None, None, None)
    box.clock += timedelta(hours=3)
    box.add()
    assert box.get() == (None, None, None)


@pytest.mark.parametrize("temperatures, expected", [
    ((5.0, 5.0, 5.0), ("within_limits", "Within 0 to 8 °C", 0)),
    ((8.0, 8.0), ("within_limits", "Within 0 to 8 °C", 0)),
    ((10.0, 6.0), ("within_limits", "15 min above 8 °C, now within the limits", 15)),
    ((5.0, 5.0, 9.0), ("check", "Now above 8 °C, 8 min so far", 8)),
    ((5.0, 5.0, -1.0), ("check", "Now below 0 °C, 5 min so far", 5)),
    ((9.0, 9.0, 5.0), ("check", "38 min above 8 °C", 38)),
    ((9.0, 9.0, 9.0, 9.0), ("check", "1 h 30 min above 8 °C", 90)),
    ((22.0,) * 5, ("poor", "2 h above 8 °C", 120)),
    ((22.0,) * 5 + (5.0,) * 3, ("poor", "2 h 25 min above 8 °C", 145)),     # does not get good again
    ((-2.0,) * 6, ("poor", "2 h 30 min below 0 °C", 150)),
])
def test_time_outside_the_limits_decides(box, temperatures, expected):
    box.add()
    box.readings(*temperatures)
    assert box.get() == expected


def test_only_the_time_since_the_item_was_added_counts(box):
    box.readings(*(22.0,) * 8)
    box.clock += timedelta(minutes=1)
    box.add()
    assert box.get() == ("check", "Now above 8 °C", 0)
    box.clock += timedelta(minutes=9)
    box.reading(22.0)
    assert box.get() == ("check", "Now above 8 °C, 9 min so far", 9)


def test_a_new_item_starts_again(box):
    box.add()
    box.readings(*(22.0,) * 6)
    assert box.get()[0] == "poor"
    box.add("Cheese")
    assert box.get()[0] == "check"


def test_gas_offline_and_missing_readings_ask_for_a_check(box):
    box.add()
    box.readings(5.0, 5.0)
    box.reading(5.0, alarm_mask=16, sequence=9)
    assert box.get()[:2] == ("check", "Gas is rising")
    box.clock += timedelta(minutes=61)
    assert box.get()[:2] == ("check", "Gas is rising")
    box.reading(5.0, sequence=10)
    assert box.get()[:2] == ("check", "Some readings are missing")
    box.clock += timedelta(minutes=61)
    assert box.get()[:2] == ("check", "The box is offline")


def test_missing_time_is_not_counted(box):
    box.add()
    box.readings(22.0, 22.0, minutes=30)
    box.clock += timedelta(hours=5)
    box.readings(22.0, 22.0, minutes=30)
    assert box.get() == ("check", "At least 1 h above 8 °C", 60)


def test_sensor_fault(box):
    box.add()
    box.reading(None, status="sensor_fault", humidity_rh=None)
    assert box.get()[:2] == ("check", "No temperature value")


def test_no_word_about_the_food(box):
    text = (Path(__file__).resolve().parents[1] / "webapp/js/format.js").read_text().split("export function conditionsView")[1].split("\n}\n")[0]
    assert not any(word in text.lower() for word in ("fresh", "safe", "spoil"))
    assert box.api.get(f"/boxes/{DEVICE}/latest").status_code == 404
    box.reading(5.0)
    assert box.api.get(f"/boxes/{DEVICE}/latest").json()["freshness_status"] is None

from datetime import datetime, timedelta, timezone
import json
from pathlib import Path
import sqlite3

from fastapi.testclient import TestClient
import pytest

from main import create_app


DEVICE = "p11-box-local-demo"
TOPIC = f"p11/box/{DEVICE}/telemetry"
ENDPOINT = f"/boxes/{DEVICE}/latest"
RECEIPT = datetime(2026, 12, 1, 15, 0, tzinfo=timezone.utc)


@pytest.fixture
def reading():
    example = Path(__file__).resolve().parents[1] / "examples/local-reading.json"
    # Measured at the moment of delivery; the tests about late readings set their own age.
    return {**json.loads(example.read_text()), "sample_age_ms": 0}


def test_latest_reading_survives_app_restart(tmp_path, reading):
    path = tmp_path / "p11.sqlite3"
    first_app = create_app(path, now=lambda: RECEIPT)
    with TestClient(first_app) as api:
        assert api.get(ENDPOINT).status_code == 404
        assert first_app.state.telemetry.ingest(TOPIC, json.dumps(reading).encode())

    second_app = create_app(path, now=lambda: RECEIPT + timedelta(minutes=2))
    with TestClient(second_app) as api:
        result = api.get(ENDPOINT)
        assert result.status_code == 200
        payload = result.json()
        assert payload["device_id"] == DEVICE
        assert payload["temperature_c"] == 21.87
        assert payload["humidity_rh"] == 35.53
        assert payload["battery_v"] is None
        assert payload["battery_percentage"] is None
        assert payload["freshness_status"] is None
        assert payload["simulated"] is True
        assert payload["received_at"] == "2026-12-01T15:00:00Z"
        assert payload["last_seen_minutes"] == 2
        assert payload["connection_status"] == "recent"
        assert payload["sensor_error"] is False
        assert api.get("/boxes/another-box/latest").status_code == 404


@pytest.mark.parametrize("voltage, expected", [
    (None, None), (0.0, None), (2.49, None), (5.0, None),          # no battery, or not a cell voltage
    (2.9, 0), (3.27, 0), (3.61, 5), (3.69, 10), (3.73, 20), (3.77, 30), (3.80, 40),  # the table itself
    (3.84, 50), (3.87, 60), (3.95, 70), (4.02, 80), (4.10, 90), (4.20, 100), (4.25, 100),
    (3.30, 0), (3.39, 0), (3.50, 5), (3.75, 25), (3.91, 65), (4.15, 95),              # in between
])
def test_battery_percentage_is_estimated_from_the_voltage(tmp_path, reading, voltage, expected):
    app = create_app(tmp_path / "p11.sqlite3", now=lambda: RECEIPT)
    reading["battery_v"] = voltage
    with TestClient(app) as api:
        assert app.state.telemetry.ingest(TOPIC, json.dumps(reading).encode())
        payload = api.get(ENDPOINT).json()
        assert payload["battery_v"] == voltage
        assert payload["battery_percentage"] == expected


def test_sensor_fault_and_offline_are_independent(tmp_path, reading):
    clock = [RECEIPT]
    app = create_app(tmp_path / "p11.sqlite3", now=lambda: clock[0])
    reading.update(status="sensor_fault", temperature_c=None, humidity_rh=None)
    with TestClient(app) as api:
        assert app.state.telemetry.ingest(TOPIC, json.dumps(reading).encode())
        clock[0] = RECEIPT + timedelta(minutes=59, seconds=59)
        assert api.get(ENDPOINT).json()["connection_status"] == "recent"
        clock[0] = RECEIPT + timedelta(minutes=60)
        payload = api.get(ENDPOINT).json()
        assert payload["connection_status"] == "offline"
        assert payload["sensor_error"] is True
        assert payload["temperature_c"] is None
        assert payload["battery_percentage"] is None
        assert payload["freshness_status"] is None


def test_previously_stored_reading_without_baseline_remains_readable(tmp_path, reading):
    path = tmp_path / "p11.sqlite3"
    app = create_app(path, now=lambda: RECEIPT)
    with TestClient(app) as api:
        with sqlite3.connect(path) as db:
            db.execute(
                "INSERT INTO latest_reading VALUES (?, ?, ?)",
                (DEVICE, RECEIPT.isoformat(), json.dumps(reading)),
            )
        response = api.get(ENDPOINT)
        assert response.status_code == 200
        assert response.json()["gas"]["baseline_adc"] is None


@pytest.mark.parametrize(("status", "mask", "gas_state"), [
    ("condition_warning", 16, "not_measured_this_cycle"),
    ("sensor_fault", 18, "fault"),
    ("condition_warning", 31, "not_measured_this_cycle"),
])
def test_gas_warning_payloads_keep_combined_mask_and_null_raw(
    tmp_path, reading, status, mask, gas_state,
):
    app = create_app(tmp_path / "p11.sqlite3", now=lambda: RECEIPT)
    reading.update(status=status, alarm_mask=mask)
    reading["gas"] = {"state": gas_state, "raw_adc": None, "baseline_adc": 350}
    with TestClient(app) as api:
        assert app.state.telemetry.ingest(TOPIC, json.dumps(reading).encode())
        payload = api.get(ENDPOINT).json()
        assert payload["alarm_mask"] == mask
        assert payload["gas"]["raw_adc"] is None
        assert payload["gas"]["baseline_adc"] == 350
        assert payload["sensor_error"] is (status == "sensor_fault")


@pytest.mark.parametrize("bad_data", [
    {"alarm_mask": -1},
    {"alarm_mask": 32},
    {"gas": {"state": "raw_only", "raw_adc": 275, "baseline_adc": "275"}},
    {"gas": {"state": "raw_only", "raw_adc": 275, "baseline_adc": 1.5}},
    {"gas": {"state": "raw_only", "raw_adc": 275, "baseline_adc": True}},
    {"device_id": "another-box"},
    {"humidity_rh": "35.53"},
    {"humidity_rh": 105},
    {"status": "fresh"},
    {"trigger": "unknown"},
    {"schema_version": "2.0"},
])
def test_invalid_messages_do_not_replace_latest(tmp_path, reading, bad_data):
    app = create_app(tmp_path / "p11.sqlite3", now=lambda: RECEIPT)
    with TestClient(app) as api:
        ingest = app.state.telemetry.ingest
        assert ingest(TOPIC, json.dumps(reading).encode())
        assert not ingest(TOPIC, json.dumps({**reading, "temperature_c": 99, **bad_data}).encode())
        assert not ingest(TOPIC, b"{invalid json")
        assert api.get(ENDPOINT).json()["temperature_c"] == 21.87


HISTORY = f"/boxes/{DEVICE}/history"


def test_history_pages_and_isolation(tmp_path, reading):
    clock = RECEIPT
    app = create_app(tmp_path / "db", now=lambda: clock)
    with TestClient(app) as api:
        ingest = app.state.telemetry.ingest
        for sequence in range(101):
            clock += timedelta(microseconds=1)
            reading.update(sequence=sequence)
            assert ingest(TOPIC, json.dumps(reading).encode())
        clock += timedelta(seconds=1)
        ingest(TOPIC, json.dumps(reading).encode(), duplicate=True)
        assert not ingest(TOPIC, b"{}")
        page = api.get(HISTORY).json()
        assert page["device_id"] == DEVICE and page["count"] == 100
        assert [r["sequence"] for r in page["readings"]] == list(range(100, 0, -1))
        cursor = page["readings"][-1]["received_at"]
        assert cursor == "2026-12-01T15:00:00.000002Z"
        older = api.get(HISTORY, params={"before": cursor, "limit": 336}).json()
        assert older["count"] == 1 and older["readings"][0]["sequence"] == 0
        assert api.get("/boxes/other/history").json() == {"device_id":"other","count":0,"readings":[]}
        for query in ("limit=0", "limit=501", "before=2026-12-11", "before=2026-02-30T00:00:00Z"):
            assert api.get(HISTORY + "?" + query).status_code == 422


def test_history_migrates_once_and_keeps_gas_gaps(tmp_path, reading):
    path = tmp_path / "db"
    with sqlite3.connect(path) as db:
        db.execute("CREATE TABLE latest_reading(device_id TEXT PRIMARY KEY, received_at TEXT, payload TEXT)")
        db.execute("INSERT INTO latest_reading VALUES(?,?,?)", (DEVICE, RECEIPT.isoformat(), json.dumps(reading)))
    app = create_app(path, now=lambda: RECEIPT + timedelta(minutes=30))
    with TestClient(app):
        reading.update(status="sensor_fault", alarm_mask=18, gas={
            "state": "not_measured_this_cycle", "raw_adc": None, "baseline_adc": 310})
        assert app.state.telemetry.ingest(TOPIC, json.dumps(reading).encode())
    with TestClient(create_app(path)) as api:
        newest, oldest = api.get(HISTORY).json()["readings"]
        assert newest["sensor_error"] and newest["simulated"]
        assert newest["gas"]["raw_adc"] is None and newest["alarm_mask"] == 18
        assert oldest["gas"]["baseline_adc"] is None
        assert api.get(HISTORY + "?limit=1").json()["readings"] == [newest]


def test_history_cursor_survives_shared_clock_tick(tmp_path, reading):
    app = create_app(tmp_path / "db", now=lambda: RECEIPT)
    with TestClient(app) as api:
        for seq in range(3):
            assert app.state.telemetry.ingest(TOPIC, json.dumps(dict(reading, sequence=seq)).encode())
        page = api.get(HISTORY + "?limit=2").json()["readings"]
        assert [row["sequence"] for row in page] == [2, 1]
        older = api.get(HISTORY, params={"before": page[-1]["received_at"]}).json()
        assert [row["sequence"] for row in older["readings"]] == [0]


def test_button_reading_with_the_same_sequence_is_its_own_row(tmp_path, reading):
    """The box keeps the sequence number for a button press; only a true MQTT resend is skipped."""
    clock = RECEIPT
    app = create_app(tmp_path / "db", now=lambda: clock)
    with TestClient(app) as api:
        timer = dict(reading, sequence=15, trigger="timer")
        button = dict(timer, trigger="button", uptime_ms=timer["uptime_ms"] + 5000)
        for message, resent in ((timer, False), (button, False), (button, True)):
            clock += timedelta(minutes=1)
            assert app.state.telemetry.ingest(TOPIC, json.dumps(message).encode(), duplicate=resent)
        page = api.get(HISTORY).json()["readings"]
        assert [(r["sequence"], r["received_at"]) for r in page] == [
            (15, "2026-12-01T15:02:00Z"), (15, "2026-12-01T15:01:00Z")]
        assert api.get(ENDPOINT).json()["trigger"] == "button"


def late(reading, sequence, minutes, **fields):
    return dict(reading, sequence=sequence, sample_age_ms=minutes * 60_000, **fields)


def rows(api):
    return [(r["sequence"], r["received_at"][11:19]) for r in api.get(HISTORY).json()["readings"]]


def test_late_readings_are_stored_at_the_time_they_were_measured(tmp_path, reading):
    """14 minutes without a connection: the box then sends everything, oldest first."""
    clock = RECEIPT
    app = create_app(tmp_path / "db", now=lambda: clock)
    with TestClient(app) as api:
        ingest = lambda message: app.state.telemetry.ingest(TOPIC, json.dumps(message).encode())
        assert ingest(dict(reading, sequence=1))
        clock += timedelta(minutes=15)
        for sequence, age in ((2, 12), (3, 9), (4, 6), (5, 3)):
            clock += timedelta(milliseconds=200)
            assert ingest(late(reading, sequence, age, temperature_c=20.0 + sequence))
        assert ingest(dict(reading, sequence=6, temperature_c=4.5))
        assert rows(api) == [(6, "15:15:00"), (5, "15:12:00"), (4, "15:09:00"),
                             (3, "15:06:00"), (2, "15:03:00"), (1, "15:00:00")]
        latest = api.get(ENDPOINT).json()
        assert latest["sequence"] == 6 and latest["last_seen_minutes"] == 0


def test_an_older_reading_never_replaces_the_latest_one(tmp_path, reading):
    clock = RECEIPT
    app = create_app(tmp_path / "db", now=lambda: clock)
    with TestClient(app) as api:
        for message in (dict(reading, sequence=5), late(reading, 3, 10), late(reading, 4, 5), late(reading, 9, 5)):
            assert app.state.telemetry.ingest(TOPIC, json.dumps(message).encode())
        assert api.get(ENDPOINT).json()["sequence"] == 5
        assert rows(api) == [(5, "15:00:00"), (9, "14:55:00"), (4, "14:55:00"), (3, "14:50:00")]


def test_a_reading_sent_again_with_a_new_age_is_stored_once(tmp_path, reading):
    """The confirmation got lost, so the box sends the same reading again later."""
    clock = RECEIPT
    app = create_app(tmp_path / "db", now=lambda: clock)
    with TestClient(app) as api:
        ingest = lambda message: app.state.telemetry.ingest(TOPIC, json.dumps(message).encode())
        assert ingest(dict(reading, sequence=7))
        clock += timedelta(minutes=5)
        assert ingest(late(reading, 7, 5))
        assert ingest(late(reading, 7, 5, trigger="button"))        # its own reading
        assert ingest(late(reading, 7, 5, temperature_c=9.9))       # a restarted box can repeat the numbers
        clock += timedelta(days=2)
        assert ingest(late(reading, 7, 5))                          # same numbers days later: a new reading
        assert api.get(HISTORY).json()["count"] == 4


@pytest.mark.parametrize("age_ms, accepted", [(24 * 3_600_000, True), (24 * 3_600_000 + 1, False), (10 ** 30, False)])
def test_an_implausible_age_is_rejected(tmp_path, reading, age_ms, accepted):
    app = create_app(tmp_path / "db", now=lambda: RECEIPT)
    with TestClient(app) as api:
        reading["sample_age_ms"] = age_ms
        assert app.state.telemetry.ingest(TOPIC, json.dumps(reading).encode()) is accepted
        assert api.get(HISTORY).json()["count"] == int(accepted)


def test_a_live_gas_reading_is_the_latest_at_its_real_time(tmp_path, reading):
    """The box heats the gas sensor for 90 s after measuring the temperature, then it sends."""
    clock = RECEIPT
    app = create_app(tmp_path / "db", now=lambda: clock)
    with TestClient(app) as api:
        assert app.state.telemetry.ingest(TOPIC, json.dumps(dict(reading, sequence=1)).encode())
        clock += timedelta(seconds=240)
        assert app.state.telemetry.ingest(
            TOPIC, json.dumps(dict(reading, sequence=2, sample_age_ms=92_000)).encode())
        latest = api.get(ENDPOINT).json()
        assert latest["sequence"] == 2 and latest["received_at"] == "2026-12-01T15:02:28Z"


def test_late_button_readings_younger_than_a_minute_keep_their_time(tmp_path, reading):
    """The first test on the real box, 28.12.2026: the same sequence and uptime_ms, 77 s and 42 s old."""
    clock = RECEIPT
    app = create_app(tmp_path / "db", now=lambda: clock)
    button = dict(reading, sequence=1, uptime_ms=10395, trigger="button")
    with TestClient(app) as api:
        for message in (dict(button, sample_age_ms=77_000, temperature_c=22.9),
                        dict(button, sample_age_ms=42_000, temperature_c=22.7),
                        dict(reading, sequence=2, sample_age_ms=300)):
            clock += timedelta(milliseconds=300)
            assert app.state.telemetry.ingest(TOPIC, json.dumps(message).encode())
        assert [r[1] for r in rows(api)] == ["15:00:00", "14:59:18", "14:58:43"]
        assert api.get(ENDPOINT).json()["sequence"] == 2

from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timedelta, timezone
import json
import sqlite3
from pathlib import Path
import time

from fastapi.testclient import TestClient
import httpx
import pytest

from advice import DISCLAIMER, INSTRUCTIONS, LOOK_AT_ITEM, SENSOR_ISSUE, breaks_rules, rule_based_tip
from gemini import AiUnavailable, GeminiClient, gemini_from_environment
from main import create_app
from limits import HUMIDITY_LIMITS_RH, TEMPERATURE_LIMITS_C
from telemetry import Telemetry


DEVICE = "p11-box-local-demo"
TOPIC = f"p11/box/{DEVICE}/telemetry"
ADVICE = f"/boxes/{DEVICE}/advice"
REFRESH = f"{ADVICE}/refresh"
START = datetime(2026, 12, 22, 12, 0, tzinfo=timezone.utc)
AI_TIP = "The box is warm. Move it to a colder shelf and keep the lid closed."
WARM_TIP = (
    "The box has been warmer than 8 °C. Keep the lid closed and check the refrigerator temperature."
)


class FakeAi:
    def __init__(self, answer=AI_TIP):
        self.answer = answer
        self.prompts = []

    def __call__(self, _instructions, prompt):
        self.prompts.append(prompt)
        if isinstance(self.answer, Exception):
            raise self.answer
        return self.answer


class Box:
    """A test client plus a movable clock and a way to deliver readings."""

    def __init__(self, path, ai):
        self.clock = START
        self.ai = ai
        self.app = create_app(path, now=lambda: self.clock, ask_ai=ai)
        self.base = json.loads(
            (Path(__file__).resolve().parents[1] / "examples/local-reading.json").read_text()
        )
        self.base["sample_age_ms"] = 0      # measured at the moment of delivery

    def deliver(self, **changes):
        assert self.app.state.telemetry.ingest(TOPIC, json.dumps({**self.base, **changes}).encode())

    def wait(self, **delta):
        self.clock += timedelta(**delta)


@pytest.fixture
def box(tmp_path):
    box = Box(tmp_path / "db", FakeAi())
    with TestClient(box.app) as box.api:
        yield box


def test_ready_response_matches_the_contract(box):
    box.ai.answer = "Gas is rising in the box. Check the stored item and air the box."
    box.deliver(alarm_mask=18)
    response = box.api.get(ADVICE)
    assert response.status_code == 200
    assert response.headers["cache-control"] == "no-store"
    assert response.json() == {
        "device_id": DEVICE,
        "state": "ready",
        "source": "ai",
        "summary": box.ai.answer,
        "inputs": {
            "item": None,
            "reading_received_at": "2026-12-22T12:00:00Z",
            "temperature_c": 21.87,
            "humidity_rh": 35.53,
            "gas_state": "raw_only",
            "gas_rising": True,
            "alarm_mask": 18,
        },
        "disclaimer": DISCLAIMER,
        "generated_at": "2026-12-22T12:00:00Z",
        "refresh_available_at": "2026-12-22T12:05:00Z",
    }


def test_no_reading_waits_without_ai_call(box):
    for response in (box.api.get(ADVICE), box.api.post(REFRESH)):
        assert response.status_code == 200
        body = response.json()
        assert body["state"] == "waiting_for_data"
        assert body["summary"] is None and body["inputs"] is None
        assert body["disclaimer"] == DISCLAIMER
    box.deliver(status="waiting_for_data", temperature_c=None, humidity_rh=None, alarm_mask=0)
    assert box.api.get(ADVICE).json()["state"] == "waiting_for_data"
    assert box.ai.prompts == []
    assert box.api.get("/boxes/bad%20id/advice").status_code == 422


@pytest.mark.parametrize("reading", [
    {"status": "sensor_fault", "temperature_c": None},
    {"status": "configuration_fault"},
    {"status": "monitoring", "humidity_rh": None},
])
def test_sensor_issue_needs_no_ai_call(box, reading):
    box.deliver(**reading)
    for body in (box.api.get(ADVICE).json(), box.api.post(REFRESH).json()):
        assert (body["state"], body["source"], body["summary"]) == (
            "sensor_issue", "rules", SENSOR_ISSUE)
        assert body["refresh_available_at"] is None
    assert box.ai.prompts == []


def test_offline_box_overrides_cached_advice(box):
    box.deliver()
    box.wait(minutes=59, seconds=59)
    assert box.api.get(ADVICE).json()["state"] == "ready"
    box.wait(seconds=1)
    assert box.api.get(ADVICE).json()["state"] == "sensor_issue"
    assert len(box.ai.prompts) == 1


def test_one_ai_call_per_reading(box):
    box.deliver()
    first = box.api.get(ADVICE).json()
    box.wait(minutes=10)
    assert box.api.get(ADVICE).json() == first
    assert len(box.ai.prompts) == 1
    box.deliver(temperature_c=5.0, alarm_mask=0)
    second = box.api.get(ADVICE).json()
    assert second["inputs"]["temperature_c"] == 5.0
    assert second["generated_at"] == "2026-12-22T12:10:00Z"
    assert len(box.ai.prompts) == 2


def test_cached_advice_survives_restart(tmp_path):
    first = Box(tmp_path / "db", FakeAi())
    with TestClient(first.app) as api:
        first.deliver()
        saved = api.get(ADVICE).json()
    second = Box(tmp_path / "db", FakeAi("Other text."))
    with TestClient(second.app) as api:
        assert api.get(ADVICE).json() == saved
        assert api.post(REFRESH).status_code == 429
    assert second.ai.prompts == []


def test_refresh_is_limited_to_once_every_five_minutes(box):
    box.deliver()
    box.api.get(ADVICE)
    box.wait(minutes=1, milliseconds=500)
    limited = box.api.post(REFRESH)
    assert limited.status_code == 429
    assert limited.json()["retry_after_seconds"] == 240
    assert limited.headers["retry-after"] == "240"
    assert len(box.ai.prompts) == 1
    box.wait(minutes=4)
    assert box.api.post(REFRESH).json()["generated_at"] == "2026-12-22T12:05:00.500000Z"
    assert box.api.post(REFRESH).status_code == 429
    assert len(box.ai.prompts) == 2


def test_parallel_requests_share_one_ai_call(tmp_path):
    calls = []

    def slow_ai(_instructions, prompt):
        calls.append(prompt)
        time.sleep(0.1)
        return AI_TIP

    box = Box(tmp_path / "db", slow_ai)
    with TestClient(box.app) as api, ThreadPoolExecutor(5) as pool:
        box.deliver()
        bodies = list(pool.map(lambda _: api.get(ADVICE).json(), range(5)))
    assert all(body == bodies[0] for body in bodies)
    assert len(calls) == 1


@pytest.mark.parametrize("answer", [
    AiUnavailable("ReadTimeout"),
    AiUnavailable("HTTP 429"),
    "Your tomatoes are safe to eat.",
    "The food looks spoiled, throw it away.",
    "Keep the lid closed and it will last 3 days.",
    "Gas is at 275 ppm.",
    "x" * 301,
    "  \n ",
])
def test_failed_or_rule_breaking_answer_uses_the_rule_tip(box, answer):
    box.ai.answer = answer
    box.deliver()
    body = box.api.get(ADVICE).json()
    assert (body["state"], body["source"], body["summary"]) == ("ready", "rules", WARM_TIP)
    box.api.get(ADVICE)
    assert len(box.ai.prompts) == 1  # a failure is not retried until refresh or a new reading


def test_ai_tip_must_mention_rising_gas(box):
    # Seen with a real reading on 22.12.2026: alarm_mask 18, but the tip was only about temperature.
    box.deliver(alarm_mask=18)
    body = box.api.get(ADVICE).json()
    assert body["source"] == "rules"
    assert body["summary"].startswith("The gas level in the box is rising.")


@pytest.mark.parametrize("answer", [
    "This is the safest shelf for the item.",
    "Eat the item soon.",
    "The item is still good.",
    "The food is fine to use.",
    "Discard the item.",
    "Throw away the tomatoes.",
    "The food may be contaminated.",
    "Bacteria may be growing.",
    "Check for mold on the item.",
    "The gas may be toxic.",
    "The item could be harmful.",
    "This may be dangerous.",
    "The item has gone stale.",
    "The food is decaying.",
    "The food is at risk.",
    "Use the item within 24 hours.",
    "It will last another 48 hours.",
    "Best before tomorrow.",
    "Use by tonight.",
    "The gas is at 5 parts per million.",
    "The food is perishable.",
    "It is not suitable for consumption.",
    "The milk went bad.",
    "The item is ripe.",
    "The item has turned sour.",
    "It is okay to cook the item.",
    "Gas is rising, the item is rotting.",
])
def test_food_judgements_are_rejected(answer):
    assert breaks_rules(answer)


@pytest.mark.parametrize("answer", [
    "The box has been warmer than 8 °C for the last 2 hours. Keep the lid closed.",
    "Gas is rising. Check the stored item and air the box.",
    "Move the box to a colder shelf and check the seal.",
    "Wipe away condensation and improve the airflow around the box.",
    "Lower the temperature to keep it within 0 to 8 degrees Celsius. Adjust the refrigerator controls to ensure proper cooling.",
    "Relocate this storage box to a colder shelf to lower the temperature from above 8 degrees Celsius. Ensure the lid remains closed to maintain airflow and humidity.",
    "Conditions are stable. Keep the lid closed and avoid opening the box too often.",
    "Humidity is good. Keep the box away from the freezer compartment.",
    "Make sure the refrigerator is not turned off and the door closes well.",
])
def test_normal_storage_tips_are_accepted(answer):
    assert not breaks_rules(answer)


def test_without_api_key_the_rules_answer(tmp_path, monkeypatch):
    monkeypatch.delenv("GEMINI_API_KEY", raising=False)
    box = Box(tmp_path / "db", gemini_from_environment())
    with TestClient(box.app) as api:
        box.deliver()
        assert api.get(ADVICE).json()["source"] == "rules"


@pytest.mark.parametrize(("changes", "start"), [
    ({"alarm_mask": 31}, "The gas level in the box is rising."),
    ({"alarm_mask": 9}, "The box is colder than 0 °C."),
    ({"alarm_mask": 2}, "The box has been warmer than 8 °C."),
    ({"alarm_mask": 12}, "The air in the box is very dry."),
    ({"alarm_mask": 8}, "The air in the box is very humid."),
    ({"alarm_mask": 0, "temperature_c": 8.0, "humidity_rh": 95.0}, "Temperature and humidity are within"),
    # Real first ESP32 message of 11.12.2026: 21.70 °C but alarm_mask still 0.
    ({"alarm_mask": 0, "temperature_c": 21.7, "humidity_rh": 43.05}, "The latest reading is outside"),
    ({"alarm_mask": 0, "temperature_c": 4.0, "humidity_rh": 96.0}, "The latest reading is outside"),
])
def test_rule_tip_priority_and_wording(box, changes, start):
    reading = Telemetry.model_validate_json(json.dumps({**box.base, **changes}))
    tip = rule_based_tip(reading)
    assert tip.startswith(start)
    assert not breaks_rules(tip)


def test_warming_gas_sensor_reading_is_accepted(box):
    box.deliver(alarm_mask=0, temperature_c=5.0,
                gas={"state": "warming", "raw_adc": None, "baseline_adc": None})
    assert box.api.get(f"/boxes/{DEVICE}/latest").json()["gas"]["state"] == "warming"
    assert box.api.get(f"/boxes/{DEVICE}/history").json()["readings"][0]["gas"]["state"] == "warming"
    assert box.api.get(ADVICE).json()["inputs"]["gas_state"] == "warming"


def gemini(handler):
    return GeminiClient("test-key", transport=httpx.MockTransport(handler))


def completed(text, status="completed"):
    return {"status": status, "steps": [
        {"type": "thought", "signature": "abc"},
        {"type": "model_output", "content": [{"type": "text", "text": text}]},
    ]}


def test_gemini_request_and_answer():
    seen = []

    def handler(request):
        seen.append(request)
        return httpx.Response(200, json=completed(AI_TIP))

    assert gemini(handler)("rules", "data") == AI_TIP
    request = seen[0]
    assert request.headers["x-goog-api-key"] == "test-key"
    assert "test-key" not in str(request.url)
    body = json.loads(request.content)
    assert (body["system_instruction"], body["input"], body["store"]) == ("rules", "data", False)


def timeout(request):
    raise httpx.ReadTimeout("slow", request=request)


@pytest.mark.parametrize("handler", [
    timeout,
    lambda _: httpx.Response(429, json={"error": {"code": 429}}),
    lambda _: httpx.Response(200, json=completed("Cut off", status="incomplete")),
    lambda _: httpx.Response(200, json={"unexpected": True}),
    lambda _: httpx.Response(200, text="not json"),
])
def test_gemini_failures_become_ai_unavailable(handler):
    with pytest.raises(AiUnavailable) as failure:
        gemini(handler)("rules", "data")
    assert "test-key" not in str(failure.value)


@pytest.mark.parametrize("alarm_mask, tip, rejected", [
    (2, "Wipe the lid dry.", True), (2, "The box is cooling down. Keep the lid closed.", False),
    (8, "Keep the lid closed.", True), (8, "The air is very humid. Wipe the lid.", False),
    (2 | 8, "Wipe away the moisture.", True), (16 | 2, "The box is warm.", True),
    (16 | 2, "The gas level is rising. Air the box.", False), (0, "Keep the lid closed.", False),
])
def test_the_tip_must_be_about_the_most_important_warning(alarm_mask, tip, rejected):
    assert breaks_rules(tip, alarm_mask=alarm_mask) is rejected


def test_instructions_state_the_same_limits_as_the_code():
    low, high = TEMPERATURE_LIMITS_C
    dry, humid = HUMIDITY_LIMITS_RH
    assert f"{low} to {high} °C and {dry} to {humid} % humidity" in INSTRUCTIONS


def test_item_name_reaches_the_ai_in_turkish(box):
    box.deliver()
    assert box.api.post(f"/boxes/{DEVICE}/items", json={"name": "Çilek", "quantity_g": 250}).status_code == 201
    box.api.get(ADVICE)
    assert "Çilek" in box.ai.prompts[0]


def facts(box, call=-1):
    return json.loads(box.ai.prompts[call])


def test_prompt_describes_the_situation_without_measured_values(box):
    for sequence in range(8):
        box.deliver(sequence=sequence, temperature_c=20.0 + sequence, alarm_mask=18)
        box.wait(minutes=30)
    box.api.get(ADVICE)
    assert facts(box) == {
        "active_warnings": ["gas rising", "too warm"],
        "temperature": {"now": "far above the upper limit", "trend": "rising"},
        "humidity": {"now": "within the limits", "trend": "steady"},
        "gas": "rising", "item": None, "previous_tips": [],
    }
    assert DEVICE not in box.ai.prompts[0] and "27" not in box.ai.prompts[0] and "275" not in box.ai.prompts[0]


@pytest.mark.parametrize("temperature, expected", [
    (-4.1, "far below the lower limit"), (-0.1, "below the lower limit"),
    (0.0, "within the limits, near the lower limit"), (0.9, "within the limits, near the lower limit"),
    (1.0, "within the limits"), (7.0, "within the limits"), (7.1, "within the limits, near the upper limit"),
    (8.0, "within the limits, near the upper limit"), (8.1, "above the upper limit"), (12.1, "far above the upper limit"),
])
def test_temperature_is_described_with_the_box_limits(box, temperature, expected):
    box.deliver(temperature_c=temperature, alarm_mask=0)
    box.api.get(ADVICE)
    assert facts(box)["temperature"] == {"now": expected, "trend": "not known yet"}


@pytest.mark.parametrize("state, expected", [
    ("raw_only", "not rising"), ("not_measured_this_cycle", "not rising"), ("warming", "warming up"),
    ("disabled", "not available"), ("fault", "not available"),
])
def test_gas_is_described_in_words(box, state, expected):
    box.deliver(alarm_mask=0, gas={"state": state, "raw_adc": 300 if state == "raw_only" else None})
    box.api.get(ADVICE)
    assert facts(box)["gas"] == expected


def step(box, minutes=3, **changes):
    """The next reading, and the app asks for advice."""
    box.wait(minutes=minutes)
    box.deliver(**{"temperature_c": 5.0, "humidity_rh": 60.0, "alarm_mask": 0, **changes})
    return box.api.get(ADVICE).json()


def test_the_same_situation_does_not_ask_the_ai_again(box):
    for i in range(20):
        body = step(box, temperature_c=5.0 + 0.02 * (i % 5), gas={"state": "not_measured_this_cycle", "raw_adc": None}
                    if i % 2 else {"state": "raw_only", "raw_adc": 300})
    assert len(box.ai.prompts) <= 2          # the second one: the trend became known
    assert body["inputs"]["reading_received_at"].startswith("2026-12-22T13:00")   # the values are always the newest


def test_a_new_warning_an_item_and_its_history_ask_at_once(box):
    step(box), step(box)
    asked = len(box.ai.prompts)
    step(box, temperature_c=9.0)
    assert len(box.ai.prompts) == asked + 1 and facts(box)["temperature"]["now"] == "above the upper limit"
    step(box, temperature_c=9.0, alarm_mask=2)
    assert len(box.ai.prompts) == asked + 2 and facts(box)["active_warnings"] == ["too warm"]
    box.api.post(f"/boxes/{DEVICE}/items", json={"name": "Süt"})
    box.api.get(ADVICE)
    assert len(box.ai.prompts) == asked + 3
    key = "outside_the_temperature_limits_since_it_was_added"
    assert facts(box)["item"] == {"name": "Süt", "history": {
        key: "never", "storage_state": "check", "freshness_estimate": "not known"}}
    seen = []
    for _ in range(45):
        step(box, temperature_c=9.0, alarm_mask=2)
        seen.append(facts(box)["item"]["history"][key])
    assert list(dict.fromkeys(seen)) == [
        "less than 30 minutes above 8 °C", "more than 30 minutes above 8 °C", "more than 2 hours above 8 °C"]
    assert len(box.ai.prompts) <= asked + 3 + 3 + 1


def test_a_new_trend_waits_fifteen_minutes(box):
    step(box), step(box)
    asked = len(box.ai.prompts)
    box.wait(minutes=20)
    step(box, temperature_c=5.0)
    asked = len(box.ai.prompts)
    step(box, minutes=16, temperature_c=6.0)
    assert len(box.ai.prompts) == asked + 1 and facts(box)["temperature"]["trend"] == "rising"
    step(box, temperature_c=4.0)             # falling now, but the tip is only 3 minutes old
    assert len(box.ai.prompts) == asked + 1
    step(box, minutes=13, temperature_c=3.0)
    assert len(box.ai.prompts) == asked + 2


def test_previous_tips_are_sent_and_the_wording_is_renewed(box):
    box.ai.answer = "Everything is fine. Keep the lid closed."
    step(box)
    box.ai.answer = "All is well in the box. Wipe the seal now and then."
    for _ in range(13):
        body = step(box, minutes=30)
    assert body["summary"] == box.ai.answer
    assert facts(box)["previous_tips"] == [box.ai.answer, "Everything is fine. Keep the lid closed."] or \
        facts(box)["previous_tips"] == ["Everything is fine. Keep the lid closed."]


def test_after_a_failure_the_next_reading_asks_again(box):
    box.ai.answer = AiUnavailable("HTTP 429")
    assert step(box)["source"] == "rules"
    assert box.api.get(ADVICE).json()["source"] == "rules" and len(box.ai.prompts) == 1
    box.ai.answer = "Everything is fine. Keep the lid closed."
    assert step(box)["source"] == "ai" and len(box.ai.prompts) == 2


def test_a_failure_keeps_a_tip_that_is_still_true(box):
    step(box), step(box)
    good = box.api.get(ADVICE).json()
    box.ai.answer = AiUnavailable("HTTP 429")
    box.wait(minutes=20)
    box.deliver(temperature_c=5.0, humidity_rh=60.0, alarm_mask=0)
    body = box.api.post(REFRESH).json()
    assert (body["source"], body["summary"]) == ("ai", good["summary"])
    assert step(box, temperature_c=9.0, alarm_mask=2)["source"] == "rules"     # not true any more


@pytest.mark.parametrize("tip, rejected", [
    ("The box is still above 8 °C. Keep the lid closed.", False),
    ("Humidity should stay between 20 and 95 %. Check the seal.", False),
    ("The milk was outside for more than 30 minutes. Put it back.", False),
    ("The box is at 9.3 °C. Keep the lid closed.", True), ("Set the refrigerator to 4 °C.", True),
])
def test_only_known_numbers_are_accepted(tip, rejected):
    assert breaks_rules(tip) is rejected


def test_a_database_from_the_version_before_is_upgraded(tmp_path):
    path = tmp_path / "db"
    with sqlite3.connect(path) as db:
        db.execute("CREATE TABLE storage_advice (device_id TEXT PRIMARY KEY, reading_received_at TEXT NOT NULL, "
                   "generated_at TEXT NOT NULL, source TEXT NOT NULL, summary TEXT NOT NULL, item_id INTEGER)")
        db.execute("INSERT INTO storage_advice VALUES (?, ?, ?, 'ai', 'Old tip.', NULL)",
                   (DEVICE, START.isoformat(), START.isoformat()))
    box = Box(path, FakeAi())
    with TestClient(box.app) as box.api:
        assert step(box)["summary"] == AI_TIP
        assert step(box)["summary"] == AI_TIP and len(box.ai.prompts) <= 2


@pytest.mark.parametrize("temperature, alarm_mask, tip, source", [
    (9.5, 2, "The box is cooling down below 8 °C. Keep the lid closed.", "rules"),
    (9.5, 2, "The box is cooling down but still above 8 °C. Keep the lid closed.", "ai"),
    (5.0, 0, "The box is still above 8 °C. Keep the lid closed.", "rules"),
    (5.0, 0, "The milk was above 8 °C for more than 30 minutes. Put it back right after use.", "ai"),
])
def test_a_tip_must_not_contradict_the_temperature(box, temperature, alarm_mask, tip, source):
    box.ai.answer = tip
    assert step(box, temperature_c=temperature, alarm_mask=alarm_mask)["source"] == source


def test_the_tip_knows_the_freshness_estimate_and_follows_it(box):
    item = box.api.post(f"/boxes/{DEVICE}/items", json={"name": "Elma"}).json()["id"]
    step(box), step(box)
    asked = len(box.ai.prompts)
    assert facts(box)["item"]["history"]["freshness_estimate"] == "on track"
    box.api.post(f"/boxes/{DEVICE}/items/{item}/check", json={"result": "changed"})
    box.ai.answer = "The apples need a look. Check them and their date now."
    assert box.api.get(ADVICE).json()["summary"] == box.ai.answer       # no new reading was needed
    assert facts(box)["item"]["history"]["freshness_estimate"] == "check now"
    box.api.get(ADVICE), step(box)
    assert len(box.ai.prompts) == asked + 1
    box.ai.answer = AiUnavailable("HTTP 429")
    box.api.post(f"/boxes/{DEVICE}/items", json={"name": "Süt", "label_date": "2026-12-01"})
    assert box.api.get(ADVICE).json()["summary"] == LOOK_AT_ITEM

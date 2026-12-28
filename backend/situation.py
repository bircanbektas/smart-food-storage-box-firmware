"""Turns readings into a described situation: what the AI needs to know, and whether it changed.

The AI is only asked again when the situation changed, so most readings cost nothing. The description holds words
instead of measured values: the app shows the values itself, and a saved tip stays true for the next readings.
"""
from datetime import datetime, timedelta
from typing import NamedTuple

from conditions import CHECK_AFTER, POOR_AFTER, judge, seconds_outside
from items import StoredItem
from limits import GAS_RISING, HUMIDITY_LIMITS_RH, TEMPERATURE_LIMITS_C
from telemetry import Telemetry


# What counts as close to a limit, far outside, and a real change (the sensor is accurate to about 0.5 °C).
TEMPERATURE_NEAR_C, TEMPERATURE_FAR_C, TEMPERATURE_CHANGE_C = 1, 4, 0.5
HUMIDITY_NEAR_RH, HUMIDITY_FAR_RH, HUMIDITY_CHANGE_RH = 5, 15, 3
TREND_READINGS = 6
TREND_WINDOW = timedelta(hours=3)

WARNINGS = ((GAS_RISING, "gas rising"), (1, "too cold"), (2, "too warm"), (4, "too dry"), (8, "too humid"))

Reading = tuple[datetime, Telemetry]


class Situation(NamedTuple):
    facts: dict         # for the AI
    urgent: list        # a change here needs a new tip now
    minor: list         # a change here can wait a little


def zone(value: float, limits: tuple[int, int], far: float) -> str:
    low, high = limits
    if value < low:
        return "far below the lower limit" if low - value > far else "below the lower limit"
    if value > high:
        return "far above the upper limit" if value - high > far else "above the upper limit"
    return "within the limits"


def near(value: float, limits: tuple[int, int], margin: float) -> str:
    low, high = limits
    if low <= value < low + margin:
        return ", near the lower limit"
    if high - margin < value <= high:
        return ", near the upper limit"
    return ""


def direction(newest_first: list[float], change: float) -> str:
    if len(newest_first) < 2:
        return "not known yet"
    difference = newest_first[0] - newest_first[-1]
    if abs(difference) < change:
        return "steady"
    return "rising" if difference > 0 else "falling"


def gas_text(reading: Telemetry) -> str:
    # The firmware keeps the warning between two gas measurements, so the bit always holds the newest answer.
    if reading.alarm_mask & GAS_RISING:
        return "rising"
    return {"warming": "warming up", "disabled": "not available", "fault": "not available"}.get(
        reading.gas.state, "not rising")


def outside_text(readings: list[Reading], since: datetime) -> str:
    above, below, _ = seconds_outside(readings, since)
    minutes = round((above + below) / 60)
    if minutes == 0:
        return "never"
    side = f"above {TEMPERATURE_LIMITS_C[1]} °C" if above >= below else f"below {TEMPERATURE_LIMITS_C[0]} °C"
    if minutes >= POOR_AFTER.total_seconds() / 60:
        return f"more than 2 hours {side}"
    if minutes >= CHECK_AFTER.total_seconds() / 60:
        return f"more than 30 minutes {side}"
    return f"less than 30 minutes {side}"


def describe(
    readings: list[Reading], item: StoredItem | None, since: datetime | None, now: datetime, freshness: str | None,
) -> Situation:
    """Oldest first. The newest reading has a temperature and a humidity. `freshness` is the state of the item."""
    at, latest = readings[-1]
    recent = [r for t, r in readings[-TREND_READINGS:] if at - t <= TREND_WINDOW][::-1]
    known = [r for r in recent if r.temperature_c is not None and r.humidity_rh is not None]
    temperature_zone = zone(latest.temperature_c, TEMPERATURE_LIMITS_C, TEMPERATURE_FAR_C)
    humidity_zone = zone(latest.humidity_rh, HUMIDITY_LIMITS_RH, HUMIDITY_FAR_RH)
    temperature_near = near(latest.temperature_c, TEMPERATURE_LIMITS_C, TEMPERATURE_NEAR_C)
    humidity_near = near(latest.humidity_rh, HUMIDITY_LIMITS_RH, HUMIDITY_NEAR_RH)
    temperature_trend = direction([r.temperature_c for r in known], TEMPERATURE_CHANGE_C)
    humidity_trend = direction([r.humidity_rh for r in known], HUMIDITY_CHANGE_RH)
    history = None
    if item:
        history = {
            "outside_the_temperature_limits_since_it_was_added": outside_text(readings, since),
            "storage_state": judge(readings, since, now)[0].replace("_", " "),
            "freshness_estimate": (freshness or "not known").replace("_", " "),
        }
    facts = {
        "active_warnings": [name for bit, name in WARNINGS if latest.alarm_mask & bit],
        "temperature": {"now": temperature_zone + temperature_near, "trend": temperature_trend},
        "humidity": {"now": humidity_zone + humidity_near, "trend": humidity_trend},
        "gas": gas_text(latest),
        "item": {"name": item.name, "history": history} if item else None,
    }
    return Situation(
        facts,
        [item.id if item else None, latest.alarm_mask, temperature_zone, humidity_zone, history, freshness],
        [temperature_near, humidity_near, temperature_trend, humidity_trend],
    )

"""How the active item has been stored since it was added: within the limits, check or poor.

This is about the storage conditions, not about the food: it never says fresh, safe or spoiled.
"""
from datetime import datetime, timedelta
from typing import Literal

from pydantic import BaseModel

from limits import GAS_RISING, TEMPERATURE_LIMITS_C
from telemetry import Telemetry, is_offline


# The 2 hours follow the common guidance for perishable food (USDA FSIS). That guidance starts at 4.4 °C (40 °F), our
# box limit is 8 °C. So "within_limits" only says what the box measured; it is not a verdict that the storage was good.
POOR_AFTER = timedelta(hours=2)
CHECK_AFTER = timedelta(minutes=30)
LONGEST_KNOWN_GAP = timedelta(minutes=45)       # the box measures at least every 30 minutes
LOOK_BACK = timedelta(days=7)

Reading = tuple[datetime, Telemetry]


class StorageConditions(BaseModel):
    device_id: str
    item_id: int | None
    state: Literal["within_limits", "check", "poor"] | None      # None: no item, or nothing measured yet
    reason: str | None
    outside_minutes: int | None


def duration_text(minutes: int) -> str:
    hours, rest = divmod(minutes, 60)
    return " ".join(part for part in (f"{hours} h" if hours else "", f"{rest} min" if rest or not hours else "") if part)


def seconds_outside(readings: list[Reading], since: datetime) -> tuple[float, float, bool]:
    """Above, below and whether time is missing. Oldest first; a straight line between two readings."""
    low, high = TEMPERATURE_LIMITS_C
    above = below = 0.0
    gaps = False
    for (start, a), (end, b) in zip(readings, readings[1:]):
        if end <= since:
            continue
        if end - start > LONGEST_KNOWN_GAP or a.temperature_c is None or b.temperature_c is None:
            gaps = True
            continue
        first, last = a.temperature_c, b.temperature_c
        if start < since:       # the item was added between these two readings
            first += (last - first) * ((since - start) / (end - start))
            start = since
        length = (end - start).total_seconds()
        above += length * share_above(first, last, high)
        below += length * share_above(-first, -last, -low)
    return above, below, gaps


def share_above(first: float, last: float, limit: float) -> float:
    if max(first, last) <= limit:
        return 0
    if min(first, last) > limit:
        return 1
    return (max(first, last) - limit) / abs(last - first)


def judge(readings: list[Reading], since: datetime, now: datetime) -> tuple[str | None, str | None, int | None]:
    if not readings:
        return None, None, None
    low, high = TEMPERATURE_LIMITS_C
    received_at, latest = readings[-1]
    above, below, gaps = seconds_outside(readings, since)
    outside = round((above + below) / 60)
    where = f"above {high} °C" if above >= below else f"below {low} °C"
    time_text = f"{'At least ' if gaps else ''}{duration_text(outside)} {where}"
    if outside >= POOR_AFTER.total_seconds() / 60:
        return "poor", time_text, outside
    if latest.alarm_mask & GAS_RISING:
        return "check", "Gas is rising", outside
    if is_offline(received_at, now):
        return "check", "The box is offline", outside
    if latest.temperature_c is None:
        return "check", "No temperature value", outside
    if outside >= CHECK_AFTER.total_seconds() / 60:
        return "check", time_text, outside
    if not low <= latest.temperature_c <= high:
        side = f"Now above {high} °C" if latest.temperature_c > high else f"Now below {low} °C"
        return "check", f"{side}, {duration_text(outside)} so far" if outside else side, outside
    if gaps:
        return "check", "Some readings are missing", outside
    return "within_limits", f"{time_text}, now within the limits" if outside else f"Within {low} to {high} °C", outside

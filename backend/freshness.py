"""Freshness estimate of an item, without a sensor for it: dates, usual storage time, storage history, what people see.

It says when to look at the food again. It never says that food is safe, fresh or spoiled.
"""
from datetime import date, datetime, timedelta, timezone
from typing import Literal

from pydantic import BaseModel

from conditions import CHECK_AFTER, POOR_AFTER, duration_text
from foods import SOURCE, SOURCE_URL, find_food
from items import StoredItem
from limits import TEMPERATURE_LIMITS_C


HOME_TIME = timezone(timedelta(hours=3))        # Türkiye: a date on a package ends at local midnight
State = Literal["on_track", "check_soon", "check_now"]
SEVERITY = {"on_track": 0, "check_soon": 1, "check_now": 2}

Check = Literal["normal", "changed"]
Change = Literal["none", "possible", "clear", "unsure"]


class Track(BaseModel):
    """The bar of the app: how much of the time is used, and from where on the state is check_soon."""
    basis: Literal["label", "usual"]
    part: float
    soon_from: float
    text: str


class Estimate(BaseModel):
    state: State | None         # None: no known food and no date
    reasons: list[str]          # the most important one first
    track: Track | None
    source: str | None
    source_url: str | None


def days_text(days: int) -> str:
    return f"{days} day{'' if days == 1 else 's'}"


def by_label(label_date: date, started: date, today: date) -> tuple[State, str, Track]:
    left = (label_date - today).days
    if left < 0:
        state, text = "check_now", f"The date on the package was {days_text(-left)} ago"
    elif left == 0:
        state, text = "check_soon", "The date on the package is today"
    else:
        state, text = "check_soon" if left == 1 else "on_track", f"{days_text(left)} left until the date on the package"
    total = max((label_date - started).days, 1)
    return state, text, Track(
        basis="label", part=min(max((today - started).days / total, 0), 1),
        soon_from=max(total - 1, 0) / total, text=f"Package date {label_date:%d.%m.%Y}")


def by_usual_time(days: tuple[int, int], note: str, started: date, today: date) -> tuple[State, str, Track]:
    shortest, longest = days
    used = max((today - started).days, 0)
    state = "on_track" if used < shortest else "check_soon" if used <= longest else "check_now"
    usual = f"{shortest} to {longest} days" if shortest != longest else days_text(longest)
    text = f"Longer here than the usual {usual}" if state == "check_now" else f"Day {used + 1}, usually kept {usual}"
    return state, text, Track(
        basis="usual", part=min(used / longest, 1), soon_from=shortest / longest,
        text=f"Usually {usual}{f' ({note})' if note else ''}")


def estimate(
    item: StoredItem, now: datetime, *, outside_minutes: int | None, check: Check | None, change: Change | None,
) -> Estimate:
    food = find_food(item.name)
    today = now.astimezone(HOME_TIME).date()
    added = item.added_at.astimezone(HOME_TIME).date()
    found: list[tuple[State, str]] = []
    track = source = None

    dates = []
    if item.label_date:
        dates.append(by_label(item.label_date, min(added, item.label_date), today))
    # After opening, the date on the package alone is not enough any more.
    if food and food.days and (item.opened_on or not item.label_date):
        dates.append(by_usual_time(food.days, food.note, item.opened_on or added, today))
        source = SOURCE
    if dates:
        state, text, track = max(dates, key=lambda d: (SEVERITY[d[0]], d[2].part))
        found.append((state, text))

    if food and food.perishable and outside_minutes:
        low, high = TEMPERATURE_LIMITS_C
        outside = timedelta(minutes=outside_minutes)
        state = "check_now" if outside >= POOR_AFTER else "check_soon" if outside >= CHECK_AFTER else None
        if state:
            found.append((state, f"Was outside {low} to {high} °C for {duration_text(outside_minutes)}"))
    if check == "changed":
        found.append(("check_now", "You noticed a change"))
    if change in ("possible", "clear"):
        found.append(("check_now" if change == "clear" else "check_soon", "The photo shows a visible change"
                      if change == "clear" else "The photo may show a change"))

    found.sort(key=lambda reason: -SEVERITY[reason[0]])
    return Estimate(
        state=found[0][0] if found else None,
        reasons=[text for _, text in found] or ["Add the date on the package for an estimate"],
        track=track, source=source, source_url=SOURCE_URL if source else None)

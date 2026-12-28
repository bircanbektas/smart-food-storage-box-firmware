from datetime import date, datetime, timedelta, timezone

import pytest

from freshness import estimate
from items import StoredItem


ADDED = datetime(2026, 12, 28, 9, 0, tzinfo=timezone.utc)
DAY = date(2026, 12, 28)


def judge(name="Chicken", days=0, label=None, opened=None, outside=0, check=None, change=None):
    item = StoredItem(id=1, name=name, quantity_g=None, added_at=ADDED, removed_at=None,
                      label_date=label and DAY + timedelta(days=label),
                      opened_on=None if opened is None else DAY + timedelta(days=opened))
    return estimate(item, ADDED + timedelta(days=days), outside_minutes=outside, check=check, change=change)


@pytest.mark.parametrize("days, state, reason", [       # raw chicken: 1 to 2 days
    (0, "on_track", "Day 1, usually kept 1 to 2 days"), (1, "check_soon", "Day 2, usually kept 1 to 2 days"),
    (2, "check_soon", "Day 3, usually kept 1 to 2 days"), (3, "check_now", "Longer here than the usual 1 to 2 days"),
])
def test_usual_time(days, state, reason):
    found = judge(days=days)
    assert (found.state, found.reasons, found.source) == (state, [reason], "USDA FoodKeeper")


@pytest.mark.parametrize("days, state, reason", [
    (0, "on_track", "5 days left until the date on the package"), (3, "on_track", "2 days left until the date on the package"),
    (4, "check_soon", "1 day left until the date on the package"), (5, "check_soon", "The date on the package is today"),
    (6, "check_now", "The date on the package was 1 day ago"),
])
def test_the_date_on_the_package(days, state, reason):
    found = judge("Milk", days=days, label=5)
    assert (found.state, found.reasons, found.source) == (state, [reason], None)


def test_the_package_counts_until_it_is_opened():
    assert judge("Yogurt", days=15, label=20).state == "on_track"               # usual time: 7 to 14 days
    assert judge("Yogurt", days=15, label=20, opened=0).state == "check_now"
    assert judge("Yogurt", days=15, label=20, opened=14).state == "on_track"
    assert judge("Yogurt", days=21, label=20, opened=20).state == "check_now"


def test_unknown_time_asks_for_the_date():
    for name in ("Milk", "Pizza"):
        found = judge(name, days=30)
        assert (found.state, found.track) == (None, None)
        assert found.reasons == ["Add the date on the package for an estimate"]


@pytest.mark.parametrize("name, minutes, state", [
    ("Yogurt", 29, "on_track"), ("Yogurt", 30, "check_soon"), ("Yogurt", 119, "check_soon"), ("Yogurt", 120, "check_now"),
    ("Apple", 600, "on_track"),                         # may be outside the refrigerator
])
def test_time_outside_the_limits_counts_for_perishable_food(name, minutes, state):
    assert judge(name, outside=minutes).state == state


def test_what_people_and_the_photo_see():
    assert judge("Apple", check="normal", change="none").state == "on_track"
    assert judge("Apple", check="changed").reasons[0] == "You noticed a change"
    assert judge("Apple", change="possible").state == "check_soon"
    assert judge("Apple", change="clear").state == "check_now"
    assert judge("Apple", change="unsure").state == "on_track"


def test_good_signs_never_hide_a_bad_one():
    found = judge(days=9, check="normal", change="none")
    assert found.state == "check_now"
    found = judge("Yogurt", days=8, outside=150, change="possible")
    assert found.state == "check_now" and found.reasons == [
        "Was outside 0 to 8 °C for 2 h 30 min", "Day 9, usually kept 7 to 14 days", "The photo may show a change"]


def test_the_bar():
    track = judge("Yogurt", days=7).track
    assert (track.basis, track.part, track.soon_from) == ("usual", 0.5, 0.5)
    assert judge("Yogurt", days=90).track.part == 1
    track = judge("Milk", days=2, label=8).track
    assert (track.basis, track.part, track.soon_from, track.text) == ("label", 0.25, 0.875, "Package date 05.01.2027")
    assert judge("Milk", label=-3).track.part == 1


def test_a_day_ends_at_local_midnight():
    item = StoredItem(id=1, name="Milk", quantity_g=None, added_at=ADDED, removed_at=None, label_date=DAY)
    late = lambda hour, minute: estimate(item, datetime(2026, 12, 28, hour, minute, tzinfo=timezone.utc),
                                         outside_minutes=0, check=None, change=None).state
    assert (late(20, 59), late(21, 0)) == ("check_soon", "check_now")


def test_no_verdict_about_the_food():
    texts = " ".join(r for days in range(0, 70, 3) for name in ("Milk", "Fish", "Apple")
                     for r in judge(name, days=days, label=20, outside=200, check="changed", change="clear").reasons)
    assert not any(word in texts.lower() for word in ("safe", "fresh", "spoil", "eat", "expired", "bad"))

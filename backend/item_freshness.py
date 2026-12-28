"""The freshness of every item in a box: joins the item, its storage history and what people saw."""
from datetime import datetime

from pydantic import BaseModel

from conditions import LONGEST_KNOWN_GAP, LOOK_BACK, judge
from freshness import Change, Check, Estimate, State, estimate
from items import ItemStore, StoredItem
from observations import ObservationStore, Photo
from telemetry import TelemetryStore


DISCLAIMER = "An estimate from dates, storage and photos. It is not a food-safety check."


class PhotoInfo(BaseModel):
    taken_at: datetime
    change: Change | None
    description: str | None


class ItemFreshness(Estimate):
    item: StoredItem
    check: Check | None
    checked_at: datetime | None
    first_photo: PhotoInfo | None
    latest_photo: PhotoInfo | None


class FreshnessList(BaseModel):
    device_id: str
    items: list[ItemFreshness]
    disclaimer: str = DISCLAIMER


class FreshnessService:
    def __init__(self, store: TelemetryStore, items: ItemStore, observations: ObservationStore, now):
        self.store = store
        self.items = items
        self.observations = observations
        self.now = now

    def current(self, device_id: str) -> FreshnessList:
        return FreshnessList(device_id=device_id, items=self._estimates(device_id, self.items.current(device_id)))

    def active_state(self, device_id: str) -> State | None:
        """The state of the newest item, for the storage advice."""
        found = self._estimates(device_id, self.items.current(device_id)[:1])
        return found[0].state if found else None

    def _estimates(self, device_id: str, items: list[StoredItem]) -> list[ItemFreshness]:
        if not items:
            return []
        now = self.now()
        # One reading from before an item was added tells the temperature at that moment.
        since = {item.id: max(item.added_at, now - LOOK_BACK) for item in items}
        readings = self.store.since(device_id, min(since.values()) - LONGEST_KNOWN_GAP)
        seen = self.observations.seen([item.id for item in items])
        found = []
        for item in items:
            own = [row for row in readings if row[0] >= since[item.id] - LONGEST_KNOWN_GAP]
            what = seen[item.id]
            result = estimate(item, now, outside_minutes=judge(own, since[item.id], now)[2],
                              check=what.check, change=what.latest.change if what.latest else None)
            found.append(ItemFreshness(
                **result.model_dump(), item=item, check=what.check, checked_at=what.checked_at,
                first_photo=info(what.first), latest_photo=info(what.latest)))
        return found


def info(photo: Photo | None) -> PhotoInfo | None:
    return PhotoInfo(**photo._asdict()) if photo else None

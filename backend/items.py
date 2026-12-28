"""Food items stored in a box. Removed items stay in the storage history."""
from contextlib import closing
from datetime import date, datetime, timezone
from pathlib import Path
import sqlite3
from typing import Annotated

from pydantic import BaseModel, ConfigDict, Field, StringConstraints


MAX_CURRENT_ITEMS = 50
COLUMNS = "id, name, quantity_g, added_at, removed_at, label_date, opened_on"

# The name is also sent to the AI, so only characters of a normal food name are accepted.
ItemName = Annotated[str, StringConstraints(
    strip_whitespace=True, min_length=1, max_length=60, pattern=r"^[\w ,.'()&/%+-]+$",
)]


class NewItem(BaseModel):
    model_config = ConfigDict(extra="forbid")

    name: ItemName
    quantity_g: Annotated[float, Field(gt=0, le=100_000, allow_inf_nan=False)] | None = None
    label_date: date | None = None      # printed on the package
    opened_on: date | None = None


class ItemDates(BaseModel):
    model_config = ConfigDict(extra="forbid")

    label_date: date | None
    opened_on: date | None


class StoredItem(BaseModel):
    id: int
    name: str
    quantity_g: float | None
    added_at: datetime
    removed_at: datetime | None
    label_date: date | None = None
    opened_on: date | None = None


class ItemList(BaseModel):
    device_id: str
    count: int
    items: list[StoredItem]


class BoxFull(Exception):
    pass


def text(day: date | None) -> str | None:
    return day.isoformat() if day else None


def to_item(row) -> StoredItem:
    return StoredItem(**dict(zip(COLUMNS.split(", "), row)))


class ItemStore:
    def __init__(self, db_path: Path, now):
        self.db_path = db_path
        self.now = now

    def initialize(self):
        with closing(sqlite3.connect(self.db_path)) as db, db:
            db.execute("""
                CREATE TABLE IF NOT EXISTS stored_items (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    device_id TEXT NOT NULL,
                    name TEXT NOT NULL,
                    quantity_g REAL,
                    added_at TEXT NOT NULL,
                    removed_at TEXT,
                    label_date TEXT,
                    opened_on TEXT
                )
            """)
            # Databases from older versions do not have the dates. The older version ignores them.
            existing = [row[1] for row in db.execute("PRAGMA table_info(stored_items)")]
            for name in ("label_date", "opened_on"):
                if name not in existing:
                    db.execute(f"ALTER TABLE stored_items ADD COLUMN {name} TEXT")

    def _select(self, condition: str, *params) -> list[StoredItem]:
        with closing(sqlite3.connect(self.db_path)) as db:
            rows = db.execute(f"SELECT {COLUMNS} FROM stored_items WHERE {condition}", params).fetchall()
        return [to_item(row) for row in rows]

    def current(self, device_id: str) -> list[StoredItem]:
        return self._select("device_id = ? AND removed_at IS NULL ORDER BY id DESC", device_id)

    def removed(self, device_id: str, limit: int) -> list[StoredItem]:
        return self._select(
            "device_id = ? AND removed_at IS NOT NULL ORDER BY removed_at DESC, id DESC LIMIT ?",
            device_id, limit,
        )

    def active(self, device_id: str) -> StoredItem | None:
        """The newest item in the box. The storage advice is about this item."""
        items = self.current(device_id)
        return items[0] if items else None

    def add(self, device_id: str, item: NewItem) -> StoredItem:
        with closing(sqlite3.connect(self.db_path)) as db, db:
            db.execute("BEGIN IMMEDIATE")
            count = db.execute(
                "SELECT COUNT(*) FROM stored_items WHERE device_id = ? AND removed_at IS NULL",
                (device_id,),
            ).fetchone()[0]
            if count >= MAX_CURRENT_ITEMS:
                raise BoxFull
            row = db.execute(
                "INSERT INTO stored_items (device_id, name, quantity_g, added_at, label_date, opened_on) "
                f"VALUES (?, ?, ?, ?, ?, ?) RETURNING {COLUMNS}",
                (device_id, item.name, item.quantity_g, self._timestamp(), text(item.label_date), text(item.opened_on)),
            ).fetchone()
        return to_item(row)

    def set_dates(self, device_id: str, item_id: int, dates: ItemDates) -> StoredItem | None:
        with closing(sqlite3.connect(self.db_path)) as db, db:
            row = db.execute(
                "UPDATE stored_items SET label_date = ?, opened_on = ? "
                f"WHERE device_id = ? AND id = ? AND removed_at IS NULL RETURNING {COLUMNS}",
                (text(dates.label_date), text(dates.opened_on), device_id, item_id),
            ).fetchone()
        return to_item(row) if row else None

    def remove(self, device_id: str, item_id: int) -> StoredItem | None:
        """Repeating the request keeps the first removal time."""
        with closing(sqlite3.connect(self.db_path)) as db, db:
            row = db.execute(
                "UPDATE stored_items SET removed_at = COALESCE(removed_at, ?) "
                f"WHERE device_id = ? AND id = ? RETURNING {COLUMNS}",
                (self._timestamp(), device_id, item_id),
            ).fetchone()
        return to_item(row) if row else None

    def _timestamp(self) -> str:
        return self.now().astimezone(timezone.utc).isoformat()

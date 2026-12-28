from contextlib import closing
from datetime import datetime, timedelta, timezone
import json
import logging
from pathlib import Path
import re
import sqlite3
from typing import Annotated, Literal

from pydantic import BaseModel, ConfigDict, Field, ValidationError


DEVICE_ID_PATTERN = r"^[a-zA-Z0-9_-]{1,64}$"
TELEMETRY_FILTER = "p11/box/+/telemetry"
TOPIC_PATTERN = re.compile(r"p11/box/([a-zA-Z0-9_-]{1,64})/telemetry")
MAX_PAYLOAD_BYTES = 8192
OFFLINE_AFTER_SECONDS = 3600
# The box keeps readings it could not send and delivers them later with their real age in sample_age_ms.
OLDEST_ACCEPTED = timedelta(hours=24)      # the box keeps 6 readings, a few hours at most
RESEND_WINDOW = timedelta(minutes=15)      # the broker can hold the first copy for 10 minutes
logger = logging.getLogger(__name__)


class GasReading(BaseModel):
    model_config = ConfigDict(strict=True)

    state: Literal["raw_only", "not_measured_this_cycle", "warming", "disabled", "fault"]
    raw_adc: Annotated[int, Field(ge=0, le=4095)] | None
    baseline_adc: int | None = None
    unit: Literal["adc_count"] | None = None


class Telemetry(BaseModel):
    model_config = ConfigDict(strict=True, allow_inf_nan=False)

    schema_version: Literal["1.0"]
    firmware_version: str
    device_id: Annotated[str, Field(pattern=DEVICE_ID_PATTERN)]
    trigger: Literal["timer", "button"]
    simulated: bool
    uptime_ms: Annotated[int, Field(ge=0)]
    sequence: Annotated[int, Field(ge=0)]
    status: Literal[
        "monitoring", "condition_warning", "sensor_fault",
        "waiting_for_data", "configuration_fault",
    ]
    alarm_mask: Annotated[int, Field(ge=0, le=31)]
    sample_age_ms: Annotated[int, Field(ge=0)]
    temperature_c: float | None
    humidity_rh: Annotated[float, Field(ge=0, le=100)] | None
    pressure_hpa: Annotated[float, Field(gt=0)] | None
    battery_v: Annotated[float, Field(ge=0)] | None
    gas: GasReading
    assessment: Literal["storage_conditions_only"]
    food_safety_verified: Literal[False]


# Rest voltage of a Li-ion cell and the charge left in it: the SOC-OCV table the firmware team chose for
# the box (two Molicel 21700 cells in parallel, so one cell voltage). The box measures before Wi-Fi starts,
# close to the rest voltage. A common table, not measured on our cells: rounded to steps of 5 %.
BATTERY_CURVE = [
    (3.27, 0), (3.61, 5), (3.69, 10), (3.73, 20), (3.77, 30), (3.80, 40),
    (3.84, 50), (3.87, 60), (3.95, 70), (4.02, 80), (4.10, 90), (4.20, 100),
]


def battery_percentage(voltage: float | None) -> int | None:
    """Estimated charge, or None when the voltage cannot come from a single Li-ion cell."""
    if voltage is None or not 2.5 <= voltage <= 4.4:
        return None
    if voltage <= BATTERY_CURVE[0][0]:
        return 0
    for (low_v, low), (high_v, high) in zip(BATTERY_CURVE, BATTERY_CURVE[1:]):
        if voltage <= high_v:
            return 5 * round((low + (high - low) * (voltage - low_v) / (high_v - low_v)) / 5)
    return 100


def is_offline(received_at: datetime, now: datetime) -> bool:
    return (now - received_at).total_seconds() >= OFFLINE_AFTER_SECONDS


class TelemetryStore:
    def __init__(self, db_path: Path, now):
        self.db_path = db_path
        self.now = now

    def initialize(self):
        self.db_path.parent.mkdir(parents=True, exist_ok=True)
        with closing(sqlite3.connect(self.db_path)) as db, db:
            db.execute("""
                CREATE TABLE IF NOT EXISTS latest_reading (
                    device_id TEXT PRIMARY KEY,
                    received_at TEXT NOT NULL,
                    payload TEXT NOT NULL
                )
            """)

            db.execute("""
                CREATE TABLE IF NOT EXISTS reading_history (
                    device_id TEXT NOT NULL,
                    received_at TEXT NOT NULL,
                    payload TEXT NOT NULL,
                    PRIMARY KEY (device_id, received_at)
                ) WITHOUT ROWID
            """)
            db.execute("""
                INSERT OR IGNORE INTO reading_history (device_id, received_at, payload)
                SELECT device_id, received_at, payload FROM latest_reading
            """)

    def history(self, device_id: str, limit: int, before: datetime | None):
        sql = "SELECT received_at, payload FROM reading_history WHERE device_id = ?"
        params = [device_id]
        if before is not None:
            sql += " AND received_at < ?"
            params.append(before.isoformat())
        with closing(sqlite3.connect(self.db_path)) as db:
            rows = db.execute(sql + " ORDER BY received_at DESC LIMIT ?", (*params, limit)).fetchall()
        return [(datetime.fromisoformat(ts), Telemetry.model_validate_json(data)) for ts, data in rows]

    def since(self, device_id: str, start: datetime) -> list[tuple[datetime, Telemetry]]:
        """Oldest first."""
        with closing(sqlite3.connect(self.db_path)) as db:
            rows = db.execute(
                "SELECT received_at, payload FROM reading_history "
                "WHERE device_id = ? AND received_at >= ? ORDER BY received_at",
                (device_id, start.astimezone(timezone.utc).isoformat()),
            ).fetchall()
        return [(datetime.fromisoformat(ts), Telemetry.model_validate_json(data)) for ts, data in rows]

    def ingest(self, topic: str, payload: bytes, *, duplicate: bool = False) -> bool:
        match = TOPIC_PATTERN.fullmatch(topic)
        if not match or len(payload) > MAX_PAYLOAD_BYTES:
            return False
        try:
            reading = Telemetry.model_validate_json(payload)
        except ValidationError:
            logger.warning("Rejected invalid telemetry for %s", match[1])
            return False
        if reading.device_id != match[1]:
            logger.warning("Rejected telemetry with a mismatched topic device ID")
            return False

        age = timedelta(milliseconds=min(reading.sample_age_ms, 10 ** 12))
        if age > OLDEST_ACCEPTED:
            logger.warning("Rejected telemetry with an implausible sample age for %s", match[1])
            return False

        data = reading.model_dump_json()
        with closing(sqlite3.connect(self.db_path)) as db, db:
            db.execute("BEGIN IMMEDIATE")
            # The time of the measurement, not of the delivery.
            received = self.now().astimezone(timezone.utc) - age
            if self._is_resend(db, reading, received, duplicate):
                return True
            prior = db.execute(
                "SELECT received_at, payload FROM latest_reading WHERE device_id = ?",
                (reading.device_id,),
            ).fetchone()
            previous = datetime.fromisoformat(prior[0]) if prior else None
            # A timestamp is also the exclusive pagination cursor for this box, so it is never used twice.
            while db.execute(
                "SELECT 1 FROM reading_history WHERE device_id = ? AND received_at = ?",
                (reading.device_id, received.isoformat()),
            ).fetchone():
                received += timedelta(microseconds=1)
            row = (reading.device_id, received.isoformat(), data)
            db.execute("INSERT INTO reading_history (device_id, received_at, payload) VALUES (?, ?, ?)", row)
            if previous is None or received > previous:
                db.execute(
                    "INSERT OR REPLACE INTO latest_reading (device_id, received_at, payload) VALUES (?, ?, ?)", row)
        return True

    @staticmethod
    def _is_resend(db, reading: Telemetry, received: datetime, duplicate: bool) -> bool:
        """A second copy of a stored reading: everything is equal except its age.

        Only near rows count, because sequence and uptime_ms repeat after the box restarts.
        """
        fields = reading.model_dump(mode="json")
        age = fields.pop("sample_age_ms")
        rows = db.execute(
            "SELECT payload FROM reading_history WHERE device_id = ? AND received_at BETWEEN ? AND ?",
            (reading.device_id, (received - RESEND_WINDOW).isoformat(), (received + RESEND_WINDOW).isoformat()),
        )
        for (payload,) in rows:
            saved = json.loads(payload)
            saved_age = saved.pop("sample_age_ms")
            if saved == fields and (duplicate or saved_age != age):
                return True
        return False

    def latest(self, device_id: str) -> tuple[datetime, Telemetry] | None:
        with closing(sqlite3.connect(self.db_path)) as db:
            row = db.execute(
                "SELECT received_at, payload FROM latest_reading WHERE device_id = ?",
                (device_id,),
            ).fetchone()
        if row is None:
            return None
        timestamp, payload = row
        return datetime.fromisoformat(timestamp), Telemetry.model_validate_json(payload)

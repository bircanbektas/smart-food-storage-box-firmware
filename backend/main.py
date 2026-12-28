import base64
import binascii
from contextlib import asynccontextmanager
from datetime import datetime, timezone
import os
from pathlib import Path
import secrets
from typing import Annotated, Literal

from fastapi import FastAPI, HTTPException, Path as ApiPath, Query, Request, Response
from fastapi.concurrency import run_in_threadpool
from fastapi.responses import JSONResponse, RedirectResponse
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel, Field

from advice import Advice, AdviceService, RefreshTooSoon
from conditions import LONGEST_KNOWN_GAP, LOOK_BACK, StorageConditions, judge
from gemini import gemini_from_environment
from item_freshness import FreshnessList, FreshnessService
from items import BoxFull, ItemDates, ItemList, ItemStore, NewItem, StoredItem
from mqtt_ingest import MqttIngest, MqttSettings
from observations import MAX_PHOTO_BYTES, Check, ComparisonFailed, ObservationStore, TooManyComparisons
from telemetry import DEVICE_ID_PATTERN, GasReading, Telemetry, TelemetryStore, battery_percentage, is_offline


WEBAPP_DIR = Path(__file__).parent / "webapp"
DASHBOARD_DIR = Path(__file__).parent / "dashboard"


class FreshStaticFiles(StaticFiles):
    """Browsers check for a newer file on every load, so phones never keep an old app."""

    async def get_response(self, path, scope):
        response = await super().get_response(path, scope)
        response.headers["Cache-Control"] = "no-cache"
        return response


class LatestReading(Telemetry):
    received_at: datetime
    last_seen_minutes: int
    connection_status: Literal["recent", "offline"]
    sensor_error: bool
    battery_percentage: Annotated[int, Field(ge=0, le=100)] | None = None
    freshness_status: Literal["fresh", "caution", "at_risk"] | None = None


class ItemCheck(BaseModel):
    result: Check


class HistoryReading(BaseModel):
    received_at: datetime
    sequence: int
    status: str
    alarm_mask: int
    temperature_c: float | None
    humidity_rh: float | None
    pressure_hpa: float | None
    battery_v: float | None
    gas: GasReading
    sensor_error: bool
    simulated: bool


class HistoryPage(BaseModel):
    device_id: str
    count: int
    readings: list[HistoryReading]


class RefreshLimited(BaseModel):
    detail: str
    retry_after_seconds: int


def password_from(header: str | None) -> str:
    """Password of an HTTP Basic header, or an empty string. The user name is not checked."""
    scheme, _, value = (header or "").partition(" ")
    if scheme.lower() != "basic":
        return ""
    try:
        return base64.b64decode(value, validate=True).decode().partition(":")[2]
    except (binascii.Error, UnicodeDecodeError):
        return ""


def now_utc() -> datetime:
    return datetime.now(timezone.utc)


def create_app(
    db_path: Path, *, now=now_utc, mqtt_settings: MqttSettings | None = None, ask_ai=None,
    access_password: str | None = None,
):
    store = TelemetryStore(db_path, now)
    items = ItemStore(db_path, now)
    observations = ObservationStore(db_path, now, ask_ai)
    freshness = FreshnessService(store, items, observations, now)
    advice = AdviceService(store, items, now, ask_ai, freshness.active_state)

    @asynccontextmanager
    async def lifespan(app: FastAPI):
        store.initialize()
        items.initialize()
        advice.initialize()
        observations.initialize()
        app.state.telemetry = store
        receiver = MqttIngest(mqtt_settings, store) if mqtt_settings else None
        app.state.receiver = receiver
        if receiver:
            receiver.start()
        try:
            yield
        finally:
            if receiver:
                receiver.stop()

    app = FastAPI(title="P11 Smart Box API", version="0.5.0", lifespan=lifespan)

    @app.middleware("http")
    async def refuse_other_sites(request: Request, call_next):
        # A saved password must not let another web page change data in this backend.
        if request.method == "POST" and request.headers.get("Sec-Fetch-Site") == "cross-site":
            return JSONResponse({"detail": "Requests from other sites are not allowed"}, 403)
        return await call_next(request)

    if access_password:
        @app.middleware("http")
        async def require_password(request: Request, call_next):
            given = password_from(request.headers.get("Authorization"))
            if request.url.path != "/health" and not secrets.compare_digest(
                given.encode(), access_password.encode(),
            ):
                return Response("Password required", status_code=401, headers={
                    "WWW-Authenticate": 'Basic realm="P11 Smart Box", charset="UTF-8"',
                    "Cache-Control": "no-store",
                })
            return await call_next(request)

    @app.get("/health")
    def health():
        receiver = app.state.receiver
        return {"mqtt_subscribed": bool(receiver and receiver.subscribed.is_set())}

    @app.get("/boxes/{device_id}/latest", response_model=LatestReading)
    def latest_reading(
        device_id: Annotated[str, ApiPath(pattern=DEVICE_ID_PATTERN)],
        response: Response,
    ):
        response.headers["Cache-Control"] = "no-store"
        saved = store.latest(device_id)
        if saved is None:
            raise HTTPException(
                status_code=404,
                detail="No telemetry received for this box",
                headers={"Cache-Control": "no-store"},
            )
        received_at, reading = saved
        current = now()
        elapsed_seconds = max(0, (current - received_at).total_seconds())
        return LatestReading(
            **reading.model_dump(),
            received_at=received_at,
            last_seen_minutes=int(elapsed_seconds // 60),
            connection_status="offline" if is_offline(received_at, current) else "recent",
            sensor_error=reading.status == "sensor_fault",
            battery_percentage=battery_percentage(reading.battery_v),
        )

    @app.get("/boxes/{device_id}/history", response_model=HistoryPage)
    def reading_history(
        device_id: Annotated[str, ApiPath(pattern=DEVICE_ID_PATTERN)],
        response: Response,
        limit: Annotated[int, Query(ge=1, le=500)] = 100,
        before: Annotated[str | None, Query(
            pattern=r"^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}(\.[0-9]{1,6})?Z$",
            description="Exclusive UTC cursor. Copy received_at from the last row.",
        )] = None,
    ):
        response.headers["Cache-Control"] = "no-store"
        try:
            cursor = datetime.fromisoformat(before) if before else None
        except ValueError:
            raise HTTPException(status_code=422, detail="Invalid UTC timestamp") from None
        readings = [
            HistoryReading(**reading.model_dump(), received_at=timestamp,
                           sensor_error=reading.status == "sensor_fault")
            for timestamp, reading in store.history(device_id, limit, cursor)
        ]
        return HistoryPage(device_id=device_id, count=len(readings), readings=readings)

    @app.get("/boxes/{device_id}/advice", response_model=Advice)
    def storage_advice(
        device_id: Annotated[str, ApiPath(pattern=DEVICE_ID_PATTERN)],
        response: Response,
    ):
        response.headers["Cache-Control"] = "no-store"
        return advice.current(device_id)

    @app.post(
        "/boxes/{device_id}/advice/refresh",
        response_model=Advice,
        responses={429: {"model": RefreshLimited}},
    )
    def refresh_storage_advice(
        device_id: Annotated[str, ApiPath(pattern=DEVICE_ID_PATTERN)],
        response: Response,
    ):
        response.headers["Cache-Control"] = "no-store"
        try:
            return advice.refresh(device_id)
        except RefreshTooSoon as limit:
            return JSONResponse(
                status_code=429,
                content={
                    "detail": "Storage advice was generated less than 5 minutes ago",
                    "retry_after_seconds": limit.retry_after_seconds,
                },
                headers={
                    "Cache-Control": "no-store",
                    "Retry-After": str(limit.retry_after_seconds),
                },
            )

    @app.get("/boxes/{device_id}/items", response_model=ItemList)
    def current_items(
        device_id: Annotated[str, ApiPath(pattern=DEVICE_ID_PATTERN)],
        response: Response,
    ):
        response.headers["Cache-Control"] = "no-store"
        found = items.current(device_id)
        return ItemList(device_id=device_id, count=len(found), items=found)

    @app.get("/boxes/{device_id}/conditions", response_model=StorageConditions)
    def storage_conditions(
        device_id: Annotated[str, ApiPath(pattern=DEVICE_ID_PATTERN)],
        response: Response,
    ):
        response.headers["Cache-Control"] = "no-store"
        item = items.active(device_id)
        if item is None:
            return StorageConditions(device_id=device_id, item_id=None, state=None, reason=None, outside_minutes=None)
        since = max(item.added_at, now() - LOOK_BACK)
        # One reading from before the item was added tells the temperature at that moment.
        readings = store.since(device_id, since - LONGEST_KNOWN_GAP)
        state, reason, outside = judge(readings, since, now())
        return StorageConditions(
            device_id=device_id, item_id=item.id, state=state, reason=reason, outside_minutes=outside)

    @app.get("/boxes/{device_id}/items/history", response_model=ItemList)
    def removed_items(
        device_id: Annotated[str, ApiPath(pattern=DEVICE_ID_PATTERN)],
        response: Response,
        limit: Annotated[int, Query(ge=1, le=500)] = 100,
    ):
        response.headers["Cache-Control"] = "no-store"
        found = items.removed(device_id, limit)
        return ItemList(device_id=device_id, count=len(found), items=found)

    @app.post("/boxes/{device_id}/items", response_model=StoredItem, status_code=201)
    def add_item(
        device_id: Annotated[str, ApiPath(pattern=DEVICE_ID_PATTERN)],
        item: NewItem,
    ):
        try:
            return items.add(device_id, item)
        except BoxFull:
            raise HTTPException(status_code=409, detail="The box already has 50 items") from None

    @app.post("/boxes/{device_id}/items/{item_id}/remove", response_model=StoredItem)
    def remove_item(
        device_id: Annotated[str, ApiPath(pattern=DEVICE_ID_PATTERN)],
        item_id: Annotated[int, ApiPath(ge=1, le=2**63 - 1)],
    ):
        removed = items.remove(device_id, item_id)
        if removed is None:
            raise HTTPException(status_code=404, detail="No such item in this box")
        observations.forget(item_id)
        return removed

    def require_item(device_id: str, item_id: int):
        if not any(item.id == item_id for item in items.current(device_id)):
            raise HTTPException(status_code=404, detail="No such item in this box")

    @app.get("/boxes/{device_id}/freshness", response_model=FreshnessList)
    def freshness_of_items(device_id: Annotated[str, ApiPath(pattern=DEVICE_ID_PATTERN)], response: Response):
        response.headers["Cache-Control"] = "no-store"
        return freshness.current(device_id)

    @app.post("/boxes/{device_id}/items/{item_id}/dates", response_model=StoredItem)
    def set_item_dates(
        device_id: Annotated[str, ApiPath(pattern=DEVICE_ID_PATTERN)],
        item_id: Annotated[int, ApiPath(ge=1, le=2**63 - 1)],
        dates: ItemDates,
    ):
        changed = items.set_dates(device_id, item_id, dates)
        if changed is None:
            raise HTTPException(status_code=404, detail="No such item in this box")
        return changed

    @app.post("/boxes/{device_id}/items/{item_id}/check", status_code=204)
    def check_item(
        device_id: Annotated[str, ApiPath(pattern=DEVICE_ID_PATTERN)],
        item_id: Annotated[int, ApiPath(ge=1, le=2**63 - 1)],
        check: ItemCheck,
    ):
        require_item(device_id, item_id)
        observations.set_check(item_id, check.result)

    @app.post("/boxes/{device_id}/items/{item_id}/photo", status_code=204)
    async def add_item_photo(
        device_id: Annotated[str, ApiPath(pattern=DEVICE_ID_PATTERN)],
        item_id: Annotated[int, ApiPath(ge=1, le=2**63 - 1)],
        request: Request,
    ):
        """The body is one JPEG file."""
        image = bytearray()
        async for part in request.stream():
            image += part
            if len(image) > MAX_PHOTO_BYTES:
                raise HTTPException(status_code=413, detail="The photo is larger than 1 MB")
        if not image.startswith(b"\xff\xd8\xff"):
            raise HTTPException(status_code=415, detail="Send the photo as JPEG")
        await run_in_threadpool(require_item, device_id, item_id)
        try:
            await run_in_threadpool(observations.add_photo, device_id, item_id, bytes(image))
        except TooManyComparisons:
            raise HTTPException(status_code=429, detail="Too many photos today", headers={"Retry-After": "3600"}) from None
        except ComparisonFailed:
            raise HTTPException(status_code=503, detail="The photo could not be compared right now") from None

    @app.get("/boxes/{device_id}/items/{item_id}/photo/{kind}", response_class=Response)
    def item_photo(
        device_id: Annotated[str, ApiPath(pattern=DEVICE_ID_PATTERN)],
        item_id: Annotated[int, ApiPath(ge=1, le=2**63 - 1)],
        kind: Literal["first", "latest"],
    ):
        require_item(device_id, item_id)
        image = observations.photo(item_id, kind)
        if image is None:
            raise HTTPException(status_code=404, detail="No such photo")
        return Response(image, media_type="image/jpeg", headers={
            "Cache-Control": "no-store", "X-Content-Type-Options": "nosniff"})

    @app.get("/", include_in_schema=False)
    def open_web_app():
        return RedirectResponse("/app/")

    # Same address as the API, so the web app needs no CORS permission.
    app.mount("/app", FreshStaticFiles(directory=WEBAPP_DIR, html=True), name="webapp")
    app.mount("/dashboard", FreshStaticFiles(directory=DASHBOARD_DIR, html=True), name="dashboard")
    return app


app = create_app(
    Path(os.getenv("P11_DB_PATH", "data/p11.sqlite3")),
    mqtt_settings=MqttSettings.from_environment(),
    ask_ai=gemini_from_environment(),
    access_password=os.getenv("P11_ACCESS_PASSWORD") or None,
)

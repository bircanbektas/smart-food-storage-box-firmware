from dataclasses import dataclass, field
import logging
import os
import sqlite3
import ssl
from threading import Event

import paho.mqtt.client as mqtt
from paho.mqtt.packettypes import PacketTypes
from paho.mqtt.properties import Properties

from telemetry import TELEMETRY_FILTER, TelemetryStore


logger = logging.getLogger(__name__)

# How long the broker keeps readings while the backend is away. The payload has no
# measurement time, so a longer wait would store old readings with a misleading time.
SESSION_EXPIRY_SECONDS = 600
KEEPALIVE_SECONDS = 20
MAX_RECONNECT_DELAY_SECONDS = 10


@dataclass(frozen=True)
class MqttSettings:
    host: str
    port: int
    tls: bool
    ca_file: str | None = None
    username: str | None = None
    password: str | None = field(default=None, repr=False)
    client_id: str | None = None

    @classmethod
    def from_environment(cls):
        host = os.getenv("MQTT_HOST", "127.0.0.1")
        tls = os.getenv("MQTT_TLS", "0") == "1"
        username = os.getenv("MQTT_USERNAME")
        password = os.getenv("MQTT_PASSWORD")
        if not tls and (host not in {"localhost", "127.0.0.1", "::1"} or username or password):
            raise ValueError("Enable MQTT_TLS=1 for a remote broker or MQTT credentials")
        if bool(username) != bool(password):
            raise ValueError("Set both MQTT_USERNAME and MQTT_PASSWORD")
        return cls(
            host=host,
            port=int(os.getenv("MQTT_PORT", "8883" if tls else "1883")),
            tls=tls,
            ca_file=os.getenv("MQTT_CA_FILE"),
            username=username,
            password=password,
            client_id=os.getenv("MQTT_CLIENT_ID") or None,
        )


class MqttIngest:
    def __init__(self, settings: MqttSettings, store: TelemetryStore):
        self.settings = settings
        self.store = store
        self.subscribed = Event()
        self.client = mqtt.Client(
            mqtt.CallbackAPIVersion.VERSION2,
            client_id=settings.client_id or "",
            protocol=mqtt.MQTTv5,
        )
        self.client.reconnect_delay_set(min_delay=1, max_delay=MAX_RECONNECT_DELAY_SECONDS)
        self.client.on_connect = self.on_connect
        self.client.on_subscribe = self.on_subscribe
        self.client.on_disconnect = self.on_disconnect
        self.client.on_message = self.on_message

        if settings.tls:
            self.client.tls_set_context(ssl.create_default_context(cafile=settings.ca_file))
        if settings.username:
            self.client.username_pw_set(settings.username, settings.password)

    def start(self):
        # A fixed client ID lets the broker keep QoS 1 readings during a short interruption.
        keep_session = self.settings.client_id is not None
        properties = Properties(PacketTypes.CONNECT)
        properties.SessionExpiryInterval = SESSION_EXPIRY_SECONDS if keep_session else 0
        self.client.connect_async(
            self.settings.host, self.settings.port, keepalive=KEEPALIVE_SECONDS,
            clean_start=not keep_session, properties=properties,
        )
        self.client.loop_start()

    def stop(self):
        self.client.disconnect()
        self.client.loop_stop()

    def on_connect(self, client, _userdata, _flags, reason, _properties):
        if reason.is_failure:
            logger.error("MQTT connection refused: %s", reason)
            return
        result, _ = client.subscribe(TELEMETRY_FILTER, qos=1)
        if result != mqtt.MQTT_ERR_SUCCESS:
            logger.error("MQTT subscription could not be sent: %s", result)

    def on_subscribe(self, _client, _userdata, _mid, reasons, _properties):
        if len(reasons) == 1 and reasons[0] == 1:
            self.subscribed.set()
            logger.info("Subscribed to %s with QoS 1", TELEMETRY_FILTER)
        else:
            logger.error("Broker did not grant a QoS 1 subscription: %s", reasons)

    def on_disconnect(self, _client, _userdata, _flags, _reason, _properties):
        self.subscribed.clear()

    def on_message(self, _client, _userdata, message):
        if message.retain:
            logger.warning("Ignored retained telemetry on subscription")
            return
        try:
            self.store.ingest(message.topic, message.payload, duplicate=message.dup)
        except sqlite3.Error:
            logger.exception("Could not store MQTT telemetry")

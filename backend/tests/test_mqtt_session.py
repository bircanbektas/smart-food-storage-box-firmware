from paho.mqtt.packettypes import PacketTypes

from mqtt_ingest import SESSION_EXPIRY_SECONDS, MqttIngest, MqttSettings


def connect_arguments(monkeypatch, client_id):
    receiver = MqttIngest(MqttSettings("127.0.0.1", 1883, False, client_id=client_id), store=None)
    calls = []
    monkeypatch.setattr(receiver.client, "connect_async", lambda *a, **kw: calls.append(kw))
    monkeypatch.setattr(receiver.client, "loop_start", lambda: None)
    receiver.start()
    return calls[0]


def test_fixed_client_id_keeps_the_session_for_a_short_interruption(monkeypatch):
    call = connect_arguments(monkeypatch, "p11-test-client")
    assert call["clean_start"] is False
    assert call["properties"].packetType == PacketTypes.CONNECT
    assert call["properties"].SessionExpiryInterval == SESSION_EXPIRY_SECONDS


def test_without_client_id_nothing_is_kept_on_the_broker(monkeypatch):
    call = connect_arguments(monkeypatch, None)
    assert call["clean_start"] is True
    assert call["properties"].SessionExpiryInterval == 0

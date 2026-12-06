"""Pipeline 01: receive packets and save them.

Input:  sensor node packets with random values (fixed seed, so every run is the same),
        as the gateway publishes them to MQTT
Pass:   every packet is saved completely; the stored device_id, battery %, GPS,
        water level and timestamp match the random values in every field;
        nothing is missing and nothing is duplicated

Runs the same code as the MQTT bridge (parse_packet -> save_readings ->
update_paddy_position) against an in-memory stand-in for MySQL, so no database
or broker is needed.
"""

import json
import random
from datetime import datetime, timedelta, timezone

import pytest

from app import mqtt_bridge
from app.services import readings as readings_module

SEED = 2026
PACKETS = 100
SAMPLES_PER_PACKET = 6
NODES = [1, 2, 3, 4, 5]
TZ_S = 7 * 3600   # gateway LOCAL_UTC_OFFSET_S (Thailand)
START_UTC = 1795410000


class FakeDb:
    """The few MySQL statements the save path uses, kept in dicts."""

    def __init__(self, devices):
        self.devices = {d: {"paddy_id": f"PADDY-{d}", "battery_pct": None} for d in devices}
        self.paddies = {f"PADDY-{d}": {"latitude": None, "longitude": None} for d in devices}
        self.readings = {}   # (device_id, recorded_at) -> row; the key is uq_device_time

    def fetch_one(self, conn, sql, **p):
        assert "FROM devices" in sql
        device = self.devices.get(p["d"])
        return {"paddy_id": device["paddy_id"]} if device else None

    def execute(self, conn, sql, **p):
        if "INSERT IGNORE INTO sensor_readings" in sql:
            key = (p["device_id"], p["recorded_at"])
            if key in self.readings:
                return Result(0)
            self.readings[key] = {"device_id": p["device_id"], "paddy_id": p["paddy_id"],
                                  "recorded_at": p["recorded_at"], "water_level_cm": p["level"]}
            return Result(1)
        if "UPDATE devices SET battery_pct" in sql:
            self.devices[p["d"]]["battery_pct"] = p["b"]
            return Result(1)
        if "UPDATE paddy" in sql:
            paddy = self.paddies[self.devices[p["d"]]["paddy_id"]]
            changed = (paddy["latitude"], paddy["longitude"]) != (p["lat"], p["lon"])
            paddy.update(latitude=p["lat"], longitude=p["lon"])
            return Result(int(changed))
        raise AssertionError(f"unexpected SQL: {sql}")


class Result:
    def __init__(self, rowcount):
        self.rowcount = rowcount


@pytest.fixture
def db(monkeypatch):
    fake = FakeDb([mqtt_bridge.device_id_for(n) for n in NODES])
    monkeypatch.setattr(readings_module, "fetch_one", fake.fetch_one)
    monkeypatch.setattr(readings_module, "execute", fake.execute)
    # alerts are Notification 01/02 (test_notification_delivery.py), not storage
    monkeypatch.setattr(readings_module, "check_alerts", lambda *args, **kwargs: [])
    return fake


def random_packets():
    """PACKETS random packets, as the sensor nodes would send them."""
    rng = random.Random(SEED)
    next_time = {n: START_UTC for n in NODES}
    packets = []
    for seq in range(PACKETS):
        node = rng.choice(NODES)
        samples = []
        for _ in range(SAMPLES_PER_PACKET):
            level_mm = None if rng.random() < 0.05 else rng.randint(-300, 300)   # 5 % no echo
            samples.append([next_time[node], level_mm])
            next_time[node] += 600   # one sample every 10 min
        packets.append({
            "gw": "GW-01", "node": node, "seq": seq,
            "lat": round(rng.uniform(13.0, 16.0), 6), "lon": round(rng.uniform(99.0, 104.0), 6),
            "bat": rng.randint(0, 100), "tz": TZ_S, "samples": samples,
        })
    return packets


def receive(packet):
    """What mqtt_bridge.on_message does with one MQTT message."""
    msg, rows = mqtt_bridge.parse_packet(json.dumps(packet).encode())
    device_id = mqtt_bridge.device_id_for(msg["node"])
    result = readings_module.save_readings(None, rows)
    if device_id not in result["unknown_devices"]:
        readings_module.update_paddy_position(None, device_id, msg["lat"], msg["lon"])
    return result


def local_time(unix_utc):
    return datetime.fromtimestamp(unix_utc, timezone(timedelta(seconds=TZ_S))).replace(tzinfo=None)


def test_every_field_of_every_packet_is_saved(db):
    packets = random_packets()
    for packet in packets:
        result = receive(packet)
        device_id = mqtt_bridge.device_id_for(packet["node"])

        assert result == {"saved": SAMPLES_PER_PACKET, "unknown_devices": [], "alerts": []}
        # battery % and GPS keep only the latest value, so check them after every packet
        assert db.devices[device_id]["battery_pct"] == packet["bat"]
        paddy = db.paddies[db.devices[device_id]["paddy_id"]]
        assert (paddy["latitude"], paddy["longitude"]) == (packet["lat"], packet["lon"])

        for unix_time, level_mm in packet["samples"]:
            row = db.readings[(device_id, local_time(unix_time))]
            assert row["water_level_cm"] == (None if level_mm is None else level_mm / 10)

    # nothing missing, nothing extra
    assert len(db.readings) == PACKETS * SAMPLES_PER_PACKET


def test_resent_packets_are_not_duplicated(db):
    packets = random_packets()
    for packet in packets:
        receive(packet)
    for packet in packets:   # the gateway sends everything again
        assert receive(packet)["saved"] == 0
    assert len(db.readings) == PACKETS * SAMPLES_PER_PACKET


def test_unknown_battery_keeps_the_last_value(db):
    first, second = random_packets()[:2]
    second["node"] = first["node"]
    second["samples"] = [[t + 86400, lv] for t, lv in second["samples"]]
    second["bat"] = None   # node couldn't read the battery
    receive(first)
    receive(second)
    assert db.devices[mqtt_bridge.device_id_for(first["node"])]["battery_pct"] == first["bat"]


def test_unregistered_node_is_not_saved(db):
    packet = random_packets()[0]
    packet["node"] = 99
    assert receive(packet) == {"saved": 0, "unknown_devices": ["NODE-0099"], "alerts": []}
    assert db.readings == {}

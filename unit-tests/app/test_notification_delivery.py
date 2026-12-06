"""Notification 01/02 delivery: from a saved reading to a Web Push on the farmer's phone.

    save_readings -> check_alerts -> notify -> push.send_to_user -> pywebpush.webpush

The database and the push service (pywebpush.webpush) are replaced by in-memory
stand-ins, so the test sees exactly which notifications would reach the phone.
"""

import json

import pytest
from pywebpush import WebPushException

from app import notify as notify_module
from app import push
from app.services import alerts
from app.services import readings as readings_module

OWNER = "user-farmer-1"
DEVICE = "NODE-0001"


class FakeDb:
    def __init__(self):
        self.device = {"low_battery_alerted": 0, "low_water_alerted": 0,
                       "owner_user_id": OWNER, "paddy_name": "North field"}
        self.notifications = []
        self.subscriptions = [{"endpoint": "https://push.example/phone", "p256dh": "k", "auth": "a"}]

    def fetch_one(self, conn, sql, **p):
        return dict(self.device) if "FROM devices d JOIN paddy" in sql else None

    def fetch_all(self, conn, sql, **p):
        return list(self.subscriptions) if p.get("u") == OWNER else []

    def execute(self, conn, sql, **p):
        if "INSERT INTO notifications" in sql:
            self.notifications.append({"id": p["id"], "user": p["uid"], "type": p["type"], "msg": p["msg"]})
        elif "UPDATE notifications" in sql:
            next(n for n in self.notifications if n["id"] == p["id"])["status"] = p["status"]
        elif "UPDATE devices SET" in sql:
            flag = sql.split("SET ")[1].split(" =")[0]
            self.device[flag] = p["v"]
        elif "DELETE FROM push_subscriptions" in sql:
            self.subscriptions = [s for s in self.subscriptions if s["endpoint"] != p["e"]]
        return None


@pytest.fixture
def db(monkeypatch):
    fake = FakeDb()
    fake.pushed = []   # what the push service received
    monkeypatch.setattr(alerts, "fetch_one", fake.fetch_one)
    monkeypatch.setattr(alerts, "execute", fake.execute)
    monkeypatch.setattr(notify_module, "execute", fake.execute)
    monkeypatch.setattr(push, "fetch_all", fake.fetch_all)
    monkeypatch.setattr(push, "execute", fake.execute)
    monkeypatch.setattr(push.settings, "vapid_public_key", "test-public")
    monkeypatch.setattr(push.settings, "vapid_private_key", "test-private")
    monkeypatch.setattr(push, "webpush", lambda subscription_info, data, **kw: fake.pushed.append(json.loads(data)))
    return fake


def packet(db, battery=None, level=None):
    """One hourly packet from the node: returns the notification types pushed to the phone."""
    before = len(db.pushed)
    alerts.check_alerts(None, DEVICE, battery, level)
    return [p["tag"] for p in db.pushed[before:]]


# ---- Notification 01: every battery value, through to the phone -------------------
@pytest.mark.parametrize("pct", range(0, 101))
def test_battery_alert_reaches_the_phone_when_and_only_when_30_or_lower(db, pct):
    assert packet(db, battery=pct) == (["low_battery"] if pct <= 30 else [])


# ---- Notification 02: every water level, through to the phone ---------------------
@pytest.mark.parametrize("mm", range(-150, 151), ids=lambda mm: f"{mm / 10:.1f}cm")
def test_pump_alert_reaches_the_phone_when_and_only_when_minus_14_or_lower(db, mm):
    level = round(mm / 10, 1)
    assert packet(db, level=level) == (["pump_water"] if mm <= -140 else [])


# ---- battery: once per problem; water: every packet while too low ---------------------
def test_battery_alert_is_sent_once_while_the_problem_lasts(db):
    assert packet(db, battery=25) == ["low_battery"]
    assert packet(db, battery=24) == []
    assert packet(db, battery=20) == []


def test_battery_alert_is_sent_again_after_recovery(db):
    assert packet(db, battery=15) == ["low_battery"]
    assert packet(db, battery=18) == []
    assert packet(db, battery=90) == []       # charged
    assert packet(db, battery=29) == ["low_battery"]


def test_water_alert_repeats_every_packet_while_too_low(db):
    assert packet(db, level=-15.0) == ["pump_water"]
    assert packet(db, level=-14.5) == ["pump_water"]   # next hour, still too low
    assert packet(db, level=-14.0) == ["pump_water"]
    assert packet(db, level=3.0) == []                 # farmer pumped water in
    assert packet(db, level=-13.9) == []
    assert packet(db, level=-14.2) == ["pump_water"]


def test_no_echo_does_not_alert_or_reset(db):
    assert packet(db, level=-16.0) == ["pump_water"]
    assert packet(db, level=None) == []                # no reading: nothing to report
    assert packet(db, level=-16.0) == ["pump_water"]


def test_missing_battery_keeps_the_state(db):
    assert packet(db, battery=10) == ["low_battery"]
    assert packet(db, battery=None) == []
    assert packet(db, battery=12) == []       # still the same problem


def test_battery_and_water_alerts_are_independent(db):
    assert sorted(packet(db, battery=5, level=-20.0)) == ["low_battery", "pump_water"]


# ---- what the farmer sees ------------------------------------------------------------
def test_alert_goes_to_the_paddy_owner_and_is_recorded(db):
    packet(db, battery=28)
    [n] = db.notifications
    assert n["user"] == OWNER and n["type"] == "low_battery" and n["status"] == "sent"
    [pushed] = db.pushed
    assert pushed["title"] == "CarbonCrops"
    assert "North field" in pushed["body"] and "28%" in pushed["body"]


def test_pump_message_shows_the_depth(db):
    packet(db, level=-14.6)
    assert "14.6 cm below the soil" in db.pushed[0]["body"]


# ---- push delivery ------------------------------------------------------------------
def test_no_device_subscribed_is_recorded_as_failed(db):
    db.subscriptions = []
    packet(db, battery=3)
    assert db.notifications[0]["status"] == "failed"


def test_expired_subscription_is_removed(db, monkeypatch):
    class Gone:
        status_code = 410

    def webpush(**kw):
        raise WebPushException("gone", response=Gone())

    monkeypatch.setattr(push, "webpush", webpush)
    assert push.send_to_user(None, OWNER, {"title": "x"}) == 0
    assert db.subscriptions == []


def test_nothing_is_sent_without_vapid_keys(db, monkeypatch):
    monkeypatch.setattr(push.settings, "vapid_private_key", "")
    assert push.send_to_user(None, OWNER, {"title": "x"}) == 0
    assert db.pushed == []


# ---- wiring: save_readings checks the newest values of each packet ------------------------
def test_save_readings_checks_the_newest_values(monkeypatch):
    calls = []
    monkeypatch.setattr(readings_module, "fetch_one", lambda conn, sql, **p: {"paddy_id": "P1"})
    monkeypatch.setattr(readings_module, "execute", lambda conn, sql, **p: type("R", (), {"rowcount": 1})())
    monkeypatch.setattr(readings_module, "check_alerts", lambda conn, d, b, w: calls.append((d, b, w)) or ["pump_water"])
    from datetime import datetime
    result = readings_module.save_readings(None, [
        {"device_id": DEVICE, "recorded_at": datetime(2026, 1, 1, 10, 0), "water_level_cm": -15.0},
        {"device_id": DEVICE, "recorded_at": datetime(2026, 1, 1, 10, 6), "water_level_cm": -5.0, "battery_pct": 40},
    ])
    assert calls == [(DEVICE, 40, -5.0)]
    assert result["alerts"] == [{"device_id": DEVICE, "type": "pump_water"}]   # reported to the caller

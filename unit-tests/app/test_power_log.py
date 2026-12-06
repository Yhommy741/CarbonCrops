"""Power logger: the gateway's hourly INA219 summary -> power_log row (mqtt_bridge.parse_power)."""

import json
from datetime import datetime

import pytest

from app import mqtt_bridge

RECEIVED = datetime(2026, 12, 7, 10, 0, 30)

SUMMARY = {
    "gw": "GW-01", "boot": 123456, "idx": 3, "dur_s": 3600, "age_s": 30, "n": 359990,
    "mAh": 1.2345, "mWh": 4.0742, "avg_mA": 1.2345, "min_mA": 0.05, "max_mA": 131.2,
    "avg_V": 3.301, "max_gap_ms": 15,
}


def parse(**changes):
    return mqtt_bridge.parse_power(json.dumps({**SUMMARY, **changes}).encode(), RECEIVED)


def test_every_field_is_kept():
    row = parse()
    assert row == {
        "gw": "GW-01", "boot": 123456, "idx": 3, "end": datetime(2026, 12, 7, 10, 0, 0),
        "dur": 3600, "n": 359990, "mah": 1.2345, "mwh": 4.0742, "avg_ma": 1.2345,
        "min_ma": 0.05, "max_ma": 131.2, "avg_v": 3.301, "gap": 15,
    }


def test_end_time_goes_back_by_the_time_it_waited_on_the_gateway():
    # sent 3 h late (WiFi was down): the period still ended at 07:00:30
    assert parse(age_s=3 * 3600)["end"] == datetime(2026, 12, 7, 7, 0, 30)


@pytest.mark.parametrize("bad", [{"dur_s": 0}, {"age_s": -5}, {"mAh": "x"}, {"gw": None, "boot": None}])
def test_bad_summary_is_rejected(bad):
    with pytest.raises((ValueError, TypeError)):
        parse(**bad)


def test_missing_field_is_rejected():
    payload = {k: v for k, v in SUMMARY.items() if k != "mAh"}
    with pytest.raises(KeyError):
        mqtt_bridge.parse_power(json.dumps(payload).encode(), RECEIVED)


def test_power_topic_does_not_go_to_the_water_handler(monkeypatch):
    seen = []
    monkeypatch.setattr(mqtt_bridge, "on_power_message", lambda m: seen.append(m.topic))
    monkeypatch.setattr(mqtt_bridge, "parse_packet", lambda p: pytest.fail("water handler called"))
    msg = type("M", (), {"topic": "carboncrops/gw/GW-01/power", "payload": b"{}"})()
    mqtt_bridge.on_message(None, None, msg)
    assert seen == ["carboncrops/gw/GW-01/power"]

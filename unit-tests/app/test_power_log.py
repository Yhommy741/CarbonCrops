"""Power logger: the gateway's per-minute INA219 summary -> power_log row (mqtt_bridge.parse_power)."""

import json
from datetime import datetime

import pytest

from app import mqtt_bridge

RECEIVED = datetime(2026, 12, 7, 10, 0, 30)

SUMMARY = {"gw": "GW-01", "boot": 123456, "idx": 3, "age_s": 30, "V": 3.301, "mA": 1.2345,
           "total_mAh": 0.0823}


def parse(**changes):
    return mqtt_bridge.parse_power(json.dumps({**SUMMARY, **changes}).encode(), RECEIVED)


def test_every_field_is_kept():
    assert parse() == {
        "gw": "GW-01", "boot": 123456, "idx": 3, "end": datetime(2026, 12, 7, 10, 0, 0),
        "v": 3.301, "ma": 1.2345, "total": 0.0823,
    }


def test_end_time_goes_back_by_the_time_it_waited_on_the_gateway():
    # sent 3 h late (WiFi was down): the period still ended at 07:00:30
    assert parse(age_s=3 * 3600)["end"] == datetime(2026, 12, 7, 7, 0, 30)


def test_small_negative_current_from_the_sensor_offset_is_kept():
    # node off: the INA219 can read a hair below 0 mA; that is data, not an error
    assert parse(mA=-0.01, total_mAh=-0.0002)["total"] == -0.0002


@pytest.mark.parametrize("bad", [{"age_s": -5}, {"V": "x"}, {"gw": None, "boot": None}])
def test_bad_summary_is_rejected(bad):
    with pytest.raises((ValueError, TypeError)):
        parse(**bad)


@pytest.mark.parametrize("field", ["gw", "boot", "idx", "V", "mA", "total_mAh"])
def test_missing_field_is_rejected(field):
    payload = {k: v for k, v in SUMMARY.items() if k != field}
    with pytest.raises(KeyError):
        mqtt_bridge.parse_power(json.dumps(payload).encode(), RECEIVED)


def test_power_topic_does_not_go_to_the_water_handler(monkeypatch):
    seen = []
    monkeypatch.setattr(mqtt_bridge, "on_power_message", lambda m: seen.append(m.topic))
    monkeypatch.setattr(mqtt_bridge, "parse_packet", lambda p: pytest.fail("water handler called"))
    msg = type("M", (), {"topic": "carboncrops/gw/GW-01/power", "payload": b"{}"})()
    mqtt_bridge.on_message(None, None, msg)
    assert seen == ["carboncrops/gw/GW-01/power"]

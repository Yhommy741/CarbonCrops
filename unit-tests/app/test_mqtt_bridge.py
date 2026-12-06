"""parse_packet: gateway JSON -> readings for save_readings (no database needed)."""

import json
from datetime import datetime

from app.mqtt_bridge import parse_packet


def packet(**extra):
    msg = {"gw": "GW-01", "node": 1, "seq": 42, "lat": 13.736717, "lon": 100.523186,
           "tz": 25200, "samples": [[1795410000, -61], [1795410600, None]]}
    msg.update(extra)
    return json.dumps(msg).encode()


def test_samples_become_readings_in_local_time():
    _, readings = parse_packet(packet())
    assert [r["device_id"] for r in readings] == ["NODE-0001", "NODE-0001"]
    assert readings[0]["recorded_at"] == datetime(2026, 11, 23, 12, 0)   # UTC+7
    assert readings[0]["water_level_cm"] == -6.1
    assert readings[1]["water_level_cm"] is None


def test_battery_goes_on_the_last_reading_only():
    _, readings = parse_packet(packet(bat=87))
    assert "battery_pct" not in readings[0]
    assert readings[-1]["battery_pct"] == 87


def test_battery_null_missing_or_out_of_range_is_not_saved():
    for extra in ({"bat": None}, {}, {"bat": 255}, {"bat": -1}):
        _, readings = parse_packet(packet(**extra))
        assert all("battery_pct" not in r for r in readings), extra

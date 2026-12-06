"""Notification 02: pump water in.

Input:  every water level -15.0 .. 15.0 cm in 0.1 cm steps (301 cases), the
        resolution the sensor node sends (mm), converted to cm the same way
        the MQTT bridge does (round(mm / 10, 1))
Pass:   alert when and only when water level <= -14 cm, for every value
"""

import pytest

from app.services.alerts import PUMP_ALERT_CM, pump_needed

ALL_MM = range(-150, 151)   # -15.0 .. 15.0 cm


def cm(mm):
    return round(mm / 10, 1)   # same conversion as mqtt_bridge.parse_packet


@pytest.mark.parametrize("mm", ALL_MM, ids=lambda mm: f"{cm(mm)}cm")
def test_alert_when_and_only_when_minus_14_or_lower(mm):
    assert pump_needed(cm(mm)) == (mm <= -140)


def test_summary_no_false_alarm_and_no_miss():
    alerts = [cm(mm) for mm in ALL_MM if pump_needed(cm(mm))]
    assert alerts == [cm(mm) for mm in range(-150, -139)]   # -15.0 .. -14.0: 11 cases
    assert len(ALL_MM) - len(alerts) == 290


def test_boundary():
    assert PUMP_ALERT_CM == -14.0
    assert pump_needed(-14.0) is True
    assert pump_needed(-13.9) is False


def test_no_reading_never_alerts():
    assert pump_needed(None) is False

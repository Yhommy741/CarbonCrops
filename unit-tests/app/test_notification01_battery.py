"""Notification 01: battery alert.

Input:  every battery level 0..100 % (101 cases)
Pass:   alert when and only when battery <= 30 %, for every value
"""

import pytest

from app.services.alerts import BATTERY_ALERT_PCT, battery_low

ALL_LEVELS = range(0, 101)


@pytest.mark.parametrize("pct", ALL_LEVELS)
def test_alert_when_and_only_when_30_or_lower(pct):
    assert battery_low(pct) == (pct <= 30)


def test_summary_no_false_alarm_and_no_miss():
    alerts = [p for p in ALL_LEVELS if battery_low(p)]
    assert alerts == list(range(0, 31))   # 0..30 alert: 31 cases
    assert len(ALL_LEVELS) - len(alerts) == 70   # 31..100 stay quiet


def test_boundary():
    assert BATTERY_ALERT_PCT == 30
    assert battery_low(30) is True
    assert battery_low(31) is False


def test_unknown_battery_never_alerts():
    assert battery_low(None) is False

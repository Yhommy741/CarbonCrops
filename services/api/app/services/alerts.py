"""When a sensor reading should alert the farmer, and sending that alert.

    Notification 01  battery <= BATTERY_ALERT_PCT  -> charge the sensor node
    Notification 02  water   <= PUMP_ALERT_CM      -> pump water into the paddy

Alerts go to the paddy's owner as Web Push (notify.py), checked on every new packet
(once an hour):

    battery  once, when it first drops to the threshold; not again until it has
             recovered (devices.low_battery_alerted). The farmer can't fix it at once.
    water    with every packet while the water stays at or below the threshold: the
             paddy needs water now, so the farmer is reminded every hour.
             (devices.low_water_alerted still records the current state.)

A resent packet (readings already saved) never alerts, see save_readings.
"""

from ..db import execute, fetch_one
from ..notify import notify

BATTERY_ALERT_PCT = 30   # % or lower: ask the farmer to charge the node
PUMP_ALERT_CM = -14.0    # cm below the soil surface or lower: pump water in


def battery_low(battery_pct):
    """True when the battery needs charging. None (not read) never alerts."""
    return battery_pct is not None and battery_pct <= BATTERY_ALERT_PCT


def pump_needed(water_level_cm):
    """True when the water is too low. None (no sensor echo) never alerts."""
    return water_level_cm is not None and water_level_cm <= PUMP_ALERT_CM


def check_alerts(conn, device_id, battery_pct=None, water_level_cm=None):
    """Alert the paddy owner about the device's latest values. Returns the alerts sent."""
    device = fetch_one(
        conn,
        """SELECT d.low_battery_alerted, d.low_water_alerted, p.owner_user_id, p.paddy_name
           FROM devices d JOIN paddy p ON p.paddy_id = d.paddy_id
           WHERE d.device_id = :d""",
        d=device_id,
    )
    if not device:
        return []

    sent = []
    # (type, state column, value, rule, repeat every packet?, message)
    rules = [
        ("low_battery", "low_battery_alerted", battery_pct, battery_low, False,
         lambda v: f'Paddy "{device["paddy_name"]}": sensor {device_id} battery is {v}%. Please charge it.'),
        ("pump_water", "low_water_alerted", water_level_cm, pump_needed, True,
         lambda v: f'Paddy "{device["paddy_name"]}": water is {abs(v):.1f} cm below the soil. Pump water in.'),
    ]
    for notif_type, flag, value, rule, repeat, message in rules:
        if value is None:
            continue   # not measured this time: keep the current state
        alert = rule(value)
        if alert and (repeat or not device[flag]):
            notify(conn, device["owner_user_id"], notif_type, message(value))
            sent.append(notif_type)
        if alert != bool(device[flag]):
            execute(conn, f"UPDATE devices SET {flag} = :v WHERE device_id = :d", v=int(alert), d=device_id)
    return sent

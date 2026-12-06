"""MQTT -> MySQL bridge: stores water level packets the LoRa gateway publishes to Mosquitto.

Run:  python -m app.mqtt_bridge   (docker compose runs it as the `mqtt-bridge` service)

Topic:   carboncrops/gw/<gateway_id>/water
Payload (one LoRa packet from one sensor node, see firmware/CarbonCrop Gateway):
    {"gw": "GW-01", "node": 1, "seq": 42, "lat": 13.736717, "lon": 100.523186, "bat": 87,
     "tz": 25200, "samples": [[1795410000, -61], [1795410001, null], ...]}
    samples = [unix time UTC, water level in mm or null when the sensor had no echo]
    bat = battery % (0-100) or null when the node couldn't read it; saved to
          devices.battery_pct (the device keeps only the latest value).
    tz = the farm's local UTC offset in seconds, set on the gateway (LOCAL_UTC_OFFSET_S).
         Readings are stored in that local time; older gateways without "tz" get UTC+7.

Node N is stored as device_id NODE-000N. Readings are kept only for devices registered
in the `devices` table (a device must belong to a paddy); others are logged and skipped.
The packet's lat/lon also sets the GPS position of that device's paddy (farmers don't
enter it in the app); 0, 0 means "no GPS fix" and is ignored.

Topic:   carboncrops/gw/<gateway_id>/power   (gateway built with env:powerlog, lab test)
Payload (one summary of the sensor node's supply, measured by the gateway's INA219):
    {"gw": "GW-01", "boot": 123456, "idx": 3, "dur_s": 3600, "age_s": 12, "n": 359990,
     "mAh": 1.234, "mWh": 4.567, "avg_mA": 1.234, "min_mA": 0.05, "max_mA": 131.2,
     "avg_V": 3.301, "max_gap_ms": 15}
    Stored in `power_log`; the period's end time = time received - age_s (the gateway
    has no clock). A summary sent twice (same gw, boot, idx) is stored once.
"""

import json
import logging
import os
import time
from datetime import datetime, timedelta, timezone

import paho.mqtt.client as mqtt

from .db import engine, execute
from .services.readings import LEVEL_MAX_CM, LEVEL_MIN_CM, save_readings, update_paddy_position

MQTT_HOST = os.getenv("MQTT_HOST", "localhost")
MQTT_PORT = int(os.getenv("MQTT_PORT", "1883"))
MQTT_USER = os.getenv("MQTT_USER") or None
MQTT_PASSWORD = os.getenv("MQTT_PASSWORD") or None
TOPIC = os.getenv("MQTT_TOPIC", "carboncrops/gw/+/water")
POWER_TOPIC = os.getenv("MQTT_POWER_TOPIC", "carboncrops/gw/+/power")

# Used when a packet has no "tz" (gateway firmware older than the tz field): Thailand, no DST
DEFAULT_TZ = timezone(timedelta(hours=7))

log = logging.getLogger("mqtt_bridge")


def device_id_for(node_id: int) -> str:
    return f"NODE-{node_id:04d}"


def packet_tz(offset_s):
    """The gateway's "tz" (UTC offset in seconds) as a timezone; UTC+7 if missing."""
    if offset_s is None:
        return DEFAULT_TZ
    offset_s = int(offset_s)
    if not -14 * 3600 <= offset_s <= 14 * 3600:
        raise ValueError(f"tz out of range: {offset_s}")
    return timezone(timedelta(seconds=offset_s))


def packet_battery(value):
    """The packet's "bat" as 0-100, or None when missing, null or out of range."""
    if value is None:
        return None
    pct = int(value)
    if not 0 <= pct <= 100:
        log.warning("battery %s %% out of range, ignored", value)
        return None
    return pct


def parse_packet(payload: bytes):
    """JSON payload -> list of reading dicts for save_readings. Raises ValueError on bad input."""
    msg = json.loads(payload)
    node = int(msg["node"])
    if not 0 <= node <= 0xFFFF:
        raise ValueError(f"node id out of range: {node}")
    device_id = device_id_for(node)
    local_tz = packet_tz(msg.get("tz"))

    battery = packet_battery(msg.get("bat"))

    readings = []
    for unix_time, level_mm in msg["samples"]:
        recorded_at = datetime.fromtimestamp(int(unix_time), local_tz).replace(tzinfo=None)
        level_cm = None if level_mm is None else round(level_mm / 10, 1)
        if level_cm is not None and not LEVEL_MIN_CM <= level_cm <= LEVEL_MAX_CM:
            log.warning("%s: level %.1f cm out of range, stored as no reading", device_id, level_cm)
            level_cm = None
        readings.append({"device_id": device_id, "recorded_at": recorded_at, "water_level_cm": level_cm})
    if readings and battery is not None:
        readings[-1]["battery_pct"] = battery   # one battery level per packet
    return msg, readings


def parse_power(payload: bytes, received: datetime):
    """Power summary JSON -> row dict for store_power. received = local time it arrived.

    Raises ValueError/KeyError/TypeError on bad input.
    """
    msg = json.loads(payload)
    age_s = int(msg.get("age_s", 0))
    if age_s < 0:
        raise ValueError(f"age_s negative: {age_s}")
    row = {
        "gw": str(msg["gw"])[:32],
        "boot": int(msg["boot"]),
        "idx": int(msg["idx"]),
        "end": (received - timedelta(seconds=age_s)).replace(microsecond=0),
        "dur": int(msg["dur_s"]),
        "n": int(msg["n"]),
        "mah": float(msg["mAh"]),
        "mwh": float(msg["mWh"]),
        "avg_ma": float(msg["avg_mA"]),
        "min_ma": float(msg["min_mA"]),
        "max_ma": float(msg["max_mA"]),
        "avg_v": float(msg["avg_V"]),
        "gap": int(msg.get("max_gap_ms", 0)),
    }
    if row["dur"] <= 0 or row["n"] < 0:
        raise ValueError(f"bad period: dur_s={row['dur']} n={row['n']}")
    return row


def store_power(conn, row):
    """Save one power summary. Returns True if new, False if it was already stored."""
    result = execute(
        conn,
        """INSERT IGNORE INTO power_log
             (gateway_id, boot_id, period_idx, period_end, duration_s, samples, charge_mah,
              energy_mwh, avg_ma, min_ma, max_ma, avg_v, max_gap_ms)
           VALUES (:gw, :boot, :idx, :end, :dur, :n, :mah, :mwh, :avg_ma, :min_ma, :max_ma,
                   :avg_v, :gap)""",
        **row,
    )
    return result.rowcount == 1


def on_power_message(message):
    try:
        row = parse_power(message.payload, datetime.now(DEFAULT_TZ).replace(tzinfo=None))
    except (ValueError, KeyError, TypeError) as err:
        log.warning("bad message on %s: %s (%r)", message.topic, err, message.payload[:200])
        return
    try:
        with engine.begin() as conn:
            new = store_power(conn, row)
    except Exception:  # DB down etc.: log and keep the bridge alive
        log.exception("could not save power summary from %s", row["gw"])
        return
    log.info(
        "gw=%s power #%s (%s s, ended %s): %.3f mAh, %.3f mWh, avg %.3f mA, max %.1f mA%s",
        row["gw"], row["idx"], row["dur"], row["end"], row["mah"], row["mwh"], row["avg_ma"],
        row["max_ma"], "" if new else " (already stored)",
    )


def _float_or_none(value):
    try:
        return None if value is None else float(value)
    except (TypeError, ValueError):
        return None


def on_connect(client, userdata, flags, reason_code, properties):
    if reason_code.is_failure:
        log.error("MQTT connect failed: %s", reason_code)
        return
    log.info("connected to %s:%s, subscribing to %s and %s", MQTT_HOST, MQTT_PORT, TOPIC, POWER_TOPIC)
    client.subscribe([(TOPIC, 1), (POWER_TOPIC, 1)])


def store_packet(conn, msg, readings):
    """Save one parsed packet: readings + battery (+ alerts), then the paddy's GPS position.

    Returns save_readings' result plus gps_updated.
    """
    device_id = device_id_for(int(msg["node"]))
    result = save_readings(conn, readings)
    result["gps_updated"] = device_id not in result["unknown_devices"] and update_paddy_position(
        conn, device_id, _float_or_none(msg.get("lat")), _float_or_none(msg.get("lon"))
    )
    return result


def on_message(client, userdata, message):
    if message.topic.endswith("/power"):
        on_power_message(message)
        return
    try:
        msg, readings = parse_packet(message.payload)
    except (ValueError, KeyError, TypeError) as err:
        log.warning("bad message on %s: %s (%r)", message.topic, err, message.payload[:200])
        return

    try:
        with engine.begin() as conn:
            result = store_packet(conn, msg, readings)
        if result["gps_updated"]:
            log.info("node %s: paddy GPS position set to %s, %s", msg.get("node"), msg.get("lat"), msg.get("lon"))
    except Exception:  # DB down etc.: log and keep the bridge alive
        log.exception("could not save packet from node %s", msg.get("node"))
        return

    if result["unknown_devices"]:
        log.warning(
            "%s is not registered in `devices` or not linked to a paddy (add a paddy with it first); %d reading(s) skipped",
            ", ".join(result["unknown_devices"]), len(readings),
        )
    else:
        alerts = ", ".join(a["type"] for a in result["alerts"])
        log.info(
            "gw=%s node=%s seq=%s: %d/%d new reading(s) saved%s",
            msg.get("gw"), msg.get("node"), msg.get("seq"), result["saved"], len(readings),
            f", alert sent: {alerts}" if alerts else "",
        )


def main():
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(name)s: %(message)s")
    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="carboncrops-bridge", clean_session=False)
    if MQTT_USER:
        client.username_pw_set(MQTT_USER, MQTT_PASSWORD)
    client.on_connect = on_connect
    client.on_message = on_message
    client.reconnect_delay_set(min_delay=1, max_delay=30)

    while True:  # the broker may still be starting
        try:
            client.connect(MQTT_HOST, MQTT_PORT, keepalive=60)
            break
        except OSError as err:
            log.warning("MQTT broker %s:%s not reachable (%s), retrying in 5 s", MQTT_HOST, MQTT_PORT, err)
            time.sleep(5)
    client.loop_forever(retry_first_connection=True)


if __name__ == "__main__":
    main()

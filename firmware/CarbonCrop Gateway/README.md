# CarbonCrop Gateway

ESP32 DOIT DevKit V1 + EBYTE E220-900T22D (+ optional INA219). Receives water-level packets from sensor nodes over LoRa (922.125 MHz) and publishes each one as JSON to Mosquitto over WiFi. With an INA219 it also measures the sensor node's power use (main README, 7.5).

Full details: [main README, sections 6 and 7](../../README.md#6-sensor-data-gateway--mqtt--database).

## Quick start

1. Copy `include/Secrets.example.h` to `include/Secrets.h` (gitignored) and set:
   - `WIFI_SSID` / `WIFI_PASSWORD`: a 2.4 GHz network
   - `MQTT_HOST`: LAN IP of the PC running Docker, or the VPS's IP/domain
   - `MQTT_USER` / `MQTT_PASSWORD`: empty for local development
   - `GSHEET_URL`: Apps Script web app URL for the power logger (`tools/power_log_sheet.gs`); empty = off
2. Open this folder in VS Code with PlatformIO, then **Build** and **Upload**.
3. Open the **Serial Monitor** (115200) and look for `[MQTT] connecting ... ok`. With an INA219, connect it before powering on and look for `[PWR] INA219 found at 0x40`.

## Files

| File | Contents |
|---|---|
| `src/main.cpp` | LoRa receive + CRC check, outbox (32 packets while offline), WiFi/MQTT |
| `include/NetConfig.h` | `GATEWAY_ID` (`GW-01`), MQTT topics, retry interval, outbox size |
| `include/Secrets.h` | WiFi and broker settings (your copy, not in git) |
| `include/PinConfig.h` | E220, LED and INA219 pins |
| `include/PowerLogger.h`, `src/PowerLogger.cpp` | Lab test: INA219 on I2C (SDA 21, SCL 22) measures the sensor node supply and prints CSV `Time_ms,Voltage_V,Current_mA,Power_mW` every 100 ms, and sends one summary (mAh, mWh, min/avg/max mA) per minute over MQTT (`power_log` table) and to Google Sheets (`GSHEET_URL`, from a task on the second core). On in the normal build; without an INA219 the gateway works as usual |
| `tools/power_log_sheet.gs` | Google Apps Script that adds each power summary as a row of a Google Sheet (setup steps at the top of the file) |
| `include/CarbonCropPacket.h`, `include/LoRaConfig.h` | Packet format and radio channel. **Must match the sensor node's copy** |
| `include/E220.h` | E220 driver (same file as in the sensor node) |

## MQTT

| Topic | Payload |
|---|---|
| `carboncrops/gw/GW-01/water` | `{"gw":"GW-01","node":1,"seq":42,"lat":..,"lon":..,"bat":87,"tz":25200,"samples":[[unix_utc, level_mm or null], ...]}` |
| `carboncrops/gw/GW-01/power` | `{"gw":"GW-01","boot":..,"idx":3,"dur_s":60,"age_s":2,"n":5999,"mAh":..,"mWh":..,"avg_mA":..,"min_mA":..,"max_mA":..,"avg_V":..,"max_gap_ms":..}` (power logger) |
| `carboncrops/gw/GW-01/status` | `online` / `offline` (retained, last will) |

Libraries: [PubSubClient](https://github.com/knolleary/pubsubclient) and Adafruit INA219 (installed automatically by PlatformIO).

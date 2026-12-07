# Unit tests

No database, MQTT broker or ESP32 board is needed. Every run gives the same result
(random data uses a fixed seed).

```
unit-tests/
├── app/        backend (services/api), pytest
└── firmware/   sensor node (firmware/CarbonCrop Sensor Node), PlatformIO + Unity on the PC
```

## Run

**App** (needs `services/api/.venv`, created by `scripts/setup-windows.ps1`):

```powershell
cd unit-tests/app
..\..\services\api\.venv\Scripts\python -m pytest -v
```

**Firmware** (needs PlatformIO and a host C++ compiler, e.g. MinGW-w64 `g++` on Windows):

```powershell
cd "firmware/CarbonCrop Sensor Node"
pio test -e native
```

The `native` env builds only the hardware-free modules (`Filter.cpp`, `Battery.cpp`) with
`firmware/stubs/Arduino.h`, whose fake ADC lets a test pick the battery voltage.

> The current sensor node `platformio.ini` has **no `native` env** (it was removed in the
> firmware update), so `pio test -e native` fails. To run the firmware tests, add this to
> `firmware/CarbonCrop Sensor Node/platformio.ini`:
>
> ```ini
> [platformio]
> test_dir = ../../unit-tests/firmware
>
> [env:native]
> platform = native
> test_framework = unity
> test_build_src = yes
> build_src_filter = -<*> +<Filter.cpp> +<Battery.cpp>
> build_flags =
>     -std=gnu++17
>     -I ../../unit-tests/firmware/stubs
> ```

## Test cases (report)

| Testcase | What is tested | Input | Pass criteria | File |
|---|---|---|---|---|
| Pipeline 01 | Receive a packet and save it | 100 random packets (5 nodes, battery 0–100 %, GPS, 6 water levels −30…30 cm each, 10 min apart, 5 % with no echo) | Every field (device_id, battery %, GPS, water level, timestamp) matches what was sent; 600 rows, none missing; resending adds nothing | `app/test_pipeline01_packet.py` |
| Pipeline 02 | Estimated Carbon Credit | Season water levels + area + days, 5 cases | Matches the hand-calculated reference (IPCC 2019 Tier 1) within 0.0001 tCO2e | `app/test_pipeline02_carbon_credit.py` |
| Notification 01 | Battery alert | Battery 0…100 % (101 cases) | Alert when and only when battery ≤ 30 % | `app/test_notification01_battery.py` (rule), `app/test_notification_delivery.py` (Web Push to the phone) |
| Notification 02 | Pump water in | Water level −15.0…15.0 cm, 0.1 cm steps (301 cases) | Alert when and only when water level ≤ −14 cm | `app/test_notification02_pump.py` (rule), `app/test_notification_delivery.py` (Web Push to the phone) |

Supporting tests:

| File | Covers |
|---|---|
| `app/test_ghg.py` | AWD phase detection: low-pass filter, wet/dry thresholds (hysteresis), phase length, final drain, sensor gaps |
| `app/test_mqtt_bridge.py` | Gateway JSON → readings: local time, battery on the last reading only |
| `app/test_power_log.py` | Power logger summary (voltage, current, total mAh) → `power_log` row: every field kept, end time from `age_s`, missing or bad fields rejected, power topic routed apart from water |
| `firmware/test_packet` | LoRa packet: 56 bytes (6 samples), CRC16, any corrupted byte rejected, battery / version / count checks |
| `firmware/test_filter` | Water level filter: mean, median, trimmed mean, missing echoes, too few readings |
| `firmware/test_battery` | Divider 100.4k / 56.7k, voltage → % (3.20 V = 100 %, 2.50 V = 0 %), status levels (fake ADC) |

## Notes

- Pipeline 01 runs the MQTT bridge's own code (`parse_packet` → `save_readings` →
  `update_paddy_position`) against an in-memory stand-in for MySQL. An end-to-end
  run through Mosquitto and the real database is a separate integration test.
- The database keeps only the latest battery % and GPS per device/paddy, so
  Pipeline 01 checks them after every packet.
- Notification 01/02: `test_notification0x_*.py` test the rule alone
  (`services/api/app/services/alerts.py`); `test_notification_delivery.py` follows each
  value through `check_alerts` → `notify` → Web Push, with the push service replaced by
  a stand-in that records what would reach the phone. It also checks the repeat rules:
  the battery alert is sent once per problem and again after it recovers; the water alert
  is sent with every packet (every hour) while the level is at or below −14 cm.
- A real phone notification is checked by hand: README 8.8, step 6.

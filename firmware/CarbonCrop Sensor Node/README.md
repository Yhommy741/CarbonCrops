# CarbonCrop Sensor Node

ESP32 DOIT DevKit V1 + ultrasonic water-level sensor + EBYTE E220-900T22D + NMEA GPS + DS3231 RTC. Measures the water level every 10 min, reads the battery and GPS and sends the 6 samples to the gateway in one LoRa packet (922.125 MHz) every hour, and deep-sleeps in between.

## Measurement sequence

`src/App.cpp` runs it as a state machine; all times are in `include/AppConfig.h`. Every wake is one sample, then deep sleep:

```
wake 1..5  [Read]         ReadRtc -> UltrasonicOn -> ReadUltrasonic x 10 -> Filter -> Sleep
wake 6     [ReadGpsLora]  read battery -> power GPS+LoRa -> PowerSettle -> WaitGps -> ReadRtc -> UltrasonicOn
                          -> ReadUltrasonic x 10 -> Filter -> Send -> Sleep
                          one wake every APP_SAMPLE_INTERVAL_MS (10 min), one packet per hour
```

**Wake-up:** before deep sleep the node sets DS3231 Alarm 1 to the next 10-min clock time; the alarm pulls INT/SQW (GPIO35, external pull-up needed) LOW and wakes the ESP32 (ext0). If the RTC has no valid time yet (no DS3231, or time lost before the first GPS fix), the ESP32 timer wakes it instead.

Field values below. `APP_BENCH_TEST 1` switches to a quick bench test: a sample every 6 s, a packet every 36 s, GPS wait 1 s, 3 ultrasonic readings (main README, 7.3).

| Setting (`AppConfig.h`) | Default | Meaning |
|---|---|---|
| `APP_SAMPLES_PER_PACKET` | `6` | Samples per packet (1–10); the last one also reads the battery and GPS and sends |
| `APP_SAMPLE_INTERVAL_MS` | `600000` (10 min) | Time between wakes. The DS3231 alarm wakes the node on clock times that are a multiple of it (xx:00, xx:10, ...). Must be longer than one ultrasonic measurement (~5 s) |
| `APP_MAX_AWAKE_MS` | `120000` | Longest wake. Past this the node stops and sleeps (samples kept) |
| `APP_WDT_TIMEOUT_S` | `15` | Hardware watchdog: a call that hangs this long resets the ESP32; that wake is then skipped |
| `APP_RTC_WAKE_BACKUP_MS` | `30000` | ESP32 timer backup, this long after the RTC alarm time, in case the alarm doesn't come |
| `APP_GPS_TIMEOUT_MS` | `60000` | Longest wait for a GPS fix on the sending wake |
| `APP_ULTRASONIC_READS` | `10` | Single ultrasonic readings per sample |
| `APP_ULTRASONIC_READ_INTERVAL_MS` | `500` | Time between those readings |

- **UltrasonicOn** powers the sensor and waits `HCSR04_WARMUP_MS` (500 ms).
- **ReadUltrasonic** calls `ultrasonicReadCm()` (one reading) `APP_ULTRASONIC_READS` times, `APP_ULTRASONIC_READ_INTERVAL_MS` apart, then powers the sensor off.
- **Filter** passes the readings to `filterApply()` (`Filter.h`), which keeps only valid ones (an echo, and at most `HCSR04_MAX_DISTANCE_CM` = 450 cm; there is no lower limit) and applies `APP_ULTRASONIC_FILTER` (mean = average). The app then applies the calibration from `HCSR04.h` and calculates the water level: h = H_s − (331.3 + 0.606·T)/2 · t, with H_s = `PIPE_SENSOR_TO_GROUND_CM` (28.915 cm, `PipeConfig.h`) and T = `HCSR04_TEMPERATURE_C` (27.1 °C, `HCSR04.h`). Each reading is printed as `[Ultrasonic] #n echo ... us = ... cm`. With fewer than `APP_ULTRASONIC_MIN_VALID` (5) valid readings, the sample is sent as "no reading".

Full details: [main README, section 7](../../README.md#7-firmware-sensor-node-and-gateway).

## Quick start

1. Set `NODE_ID` in `include/NodeConfig.h` (unique per node; node 1 = `NODE-0001` in the database).
2. Set `PIPE_SENSOR_TO_GROUND_CM` in `include/PipeConfig.h` to the measured distance from the sensor face to the soil. (`USE_DUMMY_DATA true` sends fixed water levels instead, to test only the LoRa link.)
3. Field use: `APP_BENCH_TEST 0` (`AppConfig.h`) and `RTC_SET_FROM_BUILD_TIME 0` (`NodeConfig.h`). Calibrate the battery (`BATTERY_CAL_OFFSET_V` in `Battery.h`) against a multimeter.
4. Open this folder in VS Code with PlatformIO, then **Build** and **Upload**. The DS3231 is set automatically from the first GPS fix. Indoors without GPS: `RTC_SET_FROM_BUILD_TIME 1`, `pio run -t clean`, upload, then set it back to `0` and upload again.
5. Register the node in the database before its data is saved (main README, 6.2).

## Files

| File | Contents |
|---|---|
| `src/main.cpp` | Calls `appBegin()` / `appLoop()` |
| `src/App.cpp` | Measurement state machine only (one sample per wake → send on the last → deep sleep) |
| `include/AppConfig.h` | Timing of the sequence |
| `src/Power.cpp` | GPS / LoRa MOSFET power switches and deep sleep (gates held LOW while asleep; wake by RTC alarm on GPIO35 or timer) |
| `src/Radio.cpp` | E220 on Serial2: start + set channel, send, float pins before sleep |
| `src/Rtc.cpp` | DS3231 clock on I2C (UTC), set on every wake, corrected from each GPS fix |
| `src/Gps.cpp` | NMEA GPS on Serial1: RMC parser (position + UTC time) |
| `src/Ultrasonic.cpp` | Sensor only: power on/off, `ultrasonicReadCm()` (one raw reading, no calibration) |
| `src/Filter.cpp` | Generic filter library: `filterApply()` (mean / median / trimmed mean, skips invalid) |
| `src/Battery.cpp` | LiFePO4 voltage (trimmed mean of 32 ADC readings) and SoC (OCV table + interpolation) |
| `include/NodeConfig.h` | Node ID, time zone, `RTC_SET_FROM_BUILD_TIME`, dummy data |
| `include/HCSR04.h` | Ultrasonic sensor constants: temperature, timing, valid range, calibration |
| `include/PipeConfig.h` | Pipe installation: `PIPE_SENSOR_TO_GROUND_CM` (water level = this - distance) |
| `include/Battery.h` | Battery settings (100.4k / 56.7k divider, ADC, calibration, thresholds, % table: 3.20 V = 100 %, 2.50 V = 0 %) and API |
| `include/PinConfig.h` | GPIO assignment (all pins, including the MOSFET gates, GPS UART + baud, DS3231 I2C) |
| `include/CarbonCropPacket.h`, `include/LoRaConfig.h` | Packet format and radio channel. **Must match the gateway's copy** |
| `include/E220.h` | E220 driver (same file as in the gateway) |

## Known limits

- **Clock before the first GPS fix:** if the DS3231 is missing or lost its time (flat CR2032), timestamps start from the firmware build time until the first sending wake gets a GPS fix (up to one packet interval).
- **No GPS fix:** the packet carries position 0, 0 (the time still comes from the DS3231).
- **Ultrasonic blind zone:** close readings are kept (no lower limit), but the sensor can't measure reliably inside its blind zone (JSN-SR04T ~20 cm): with H_s = 28.915 cm, levels above about +9 cm are unreliable.
- **Battery % from voltage is approximate:** the curve is flat in the middle, so an uncalibrated ADC (~0.1 V off) can move the % a lot. Calibrate `BATTERY_CAL_*` with a multimeter. The gateway's power logger (INA219, main README 7.5) measures the real consumption.

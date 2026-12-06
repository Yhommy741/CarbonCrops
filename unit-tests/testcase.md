# Manual test: Notification 01 / 02 with real packets (Postman, MQTT)

Each test sends a **real packet**: the exact JSON the LoRa gateway publishes to Mosquitto
for one sensor-node packet: one packet per hour with 6 readings taken 10 minutes apart.
It goes through the same path as in the field:

```
Postman (MQTT) → Mosquitto → mqtt-bridge → parse_packet → save_readings
   → check_alerts → Web Push → service worker → pop-up on the phone / PC
```

The expected results below were checked by running every packet through the bridge code
(with an in-memory database and push service) before writing this sheet.

## 1. Before you start

1. **Backend running with Web Push keys.** `VAPID_PUBLIC_KEY` / `VAPID_PRIVATE_KEY` set in
   `.env` (README 8.3), migration `007_push_notifications.sql` applied, `docker compose up -d`.
2. **Web app opened as a built app**, not `npm run dev`: the VPS (HTTPS), or in `apps/web`
   run `npm run build` then `npm run preview` and open `http://localhost:4173`.
3. **Sign in as `FarmerA`** and add a paddy with sensor ID **`NODE-0001`** (README 6.2).
4. **Tap the bell 🔔** in the header and allow notifications. The pop-up
   *"Notifications are on."* must appear; if not, check the browser / OS notification
   settings (Windows: Settings → System → Notifications, Do Not Disturb off).
5. **Reset before each full run.** The packets have fixed times (7/12/2026 08:00 onwards),
   and a time that is already saved is ignored, so clear them and the alert state:

   ```bash
   docker compose exec db mysql -ucarboncrops -pcarboncrops carboncrops -e "
     DELETE FROM sensor_readings WHERE device_id = 'NODE-0001' AND recorded_at >= '2026-12-07';
     UPDATE devices SET low_battery_alerted = 0, low_water_alerted = 0 WHERE device_id = 'NODE-0001';"
   ```

6. **Watch the bridge log** in a terminal while testing:

   ```bash
   docker compose logs -f mqtt-bridge
   ```

   Each packet logs `gw=GW-01 node=1 seq=N: 6/6 new reading(s) saved`.

## 2. Postman setup (MQTT request)

1. Postman → **New → MQTT**.
2. Server URL: `mqtt://localhost:1883` (VPS: `mqtt://<server-ip>:1883`, and under
   *Authorization* the `MQTT_USER` / `MQTT_PASSWORD` from `.env`). Click **Connect**.
3. In the *Message* box: topic **`carboncrops/gw/GW-01/water`**, QoS 1, format JSON.
4. Paste a packet (the whole `json` block) from below and click **Send**. Wait a few seconds for the pop-up.

**Send the packets in order.** The battery alert is sent once per problem and again only after
the battery has recovered; the water alert is sent with **every** packet while the water is
at or below −14 cm. The later cases depend on the earlier ones.

Packet fields:

| Field | Content | Example |
|---|---|---|
| `node` | Device ID: node 1 is stored as `device_id` `NODE-0001` | `1` |
| `bat` | Battery % (`null` = not read) | `87` |
| `lat`, `lon` | GPS | `14.474418`, `100.117302` |
| `samples` | 6 × `[record time, water level]`, one every 10 min. Time = Unix seconds (UTC), level = mm (`-140` = −14.0 cm, `null` = no echo) | `[[1796605200, 30], [1796605800, 30], …]` |
| `gw`, `seq`, `tz` | Added by the gateway: gateway ID, packet counter, farm time zone (UTC+7) | `"GW-01"`, `2`, `25200` |

The alert uses the packet's battery and its **newest** water level.

## 3. Notification 01: battery (alert when battery ≤ 30 %)

### N1-1: 31 > 30 (just above the boundary)

- Expected pop-up: **None**
- Expected log: `6/6 new reading(s) saved`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 31 % |
| Sample 1: time, water level | 07/12/2026 08:00 (`1796605200`), +3.0 cm |
| Sample 2: time, water level | 07/12/2026 08:10 (`1796605800`), +3.0 cm |
| Sample 3: time, water level | 07/12/2026 08:20 (`1796606400`), +3.0 cm |
| Sample 4: time, water level | 07/12/2026 08:30 (`1796607000`), +3.0 cm |
| Sample 5: time, water level | 07/12/2026 08:40 (`1796607600`), +3.0 cm |
| Sample 6: time, water level | 07/12/2026 08:50 (`1796608200`), +3.0 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 1,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 31,
  "tz": 25200,
  "samples": [
    [1796605200, 30],
    [1796605800, 30],
    [1796606400, 30],
    [1796607000, 30],
    [1796607600, 30],
    [1796608200, 30]
  ]
}
```

### N1-2: 30 <= 30 (boundary)

- Expected pop-up: **Yes:** Low battery — *Paddy "…": sensor NODE-0001 battery is 30%. Please charge it.*
- Expected log: `6/6 new reading(s) saved, alert sent: low_battery`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 30 % |
| Sample 1: time, water level | 07/12/2026 09:00 (`1796608800`), +3.0 cm |
| Sample 2: time, water level | 07/12/2026 09:10 (`1796609400`), +3.0 cm |
| Sample 3: time, water level | 07/12/2026 09:20 (`1796610000`), +3.0 cm |
| Sample 4: time, water level | 07/12/2026 09:30 (`1796610600`), +3.0 cm |
| Sample 5: time, water level | 07/12/2026 09:40 (`1796611200`), +3.0 cm |
| Sample 6: time, water level | 07/12/2026 09:50 (`1796611800`), +3.0 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 2,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 30,
  "tz": 25200,
  "samples": [
    [1796608800, 30],
    [1796609400, 30],
    [1796610000, 30],
    [1796610600, 30],
    [1796611200, 30],
    [1796611800, 30]
  ]
}
```

### N1-3: still the same low battery: not repeated

- Expected pop-up: **None**
- Expected log: `6/6 new reading(s) saved`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 20 % |
| Sample 1: time, water level | 07/12/2026 10:00 (`1796612400`), +3.0 cm |
| Sample 2: time, water level | 07/12/2026 10:10 (`1796613000`), +3.0 cm |
| Sample 3: time, water level | 07/12/2026 10:20 (`1796613600`), +3.0 cm |
| Sample 4: time, water level | 07/12/2026 10:30 (`1796614200`), +3.0 cm |
| Sample 5: time, water level | 07/12/2026 10:40 (`1796614800`), +3.0 cm |
| Sample 6: time, water level | 07/12/2026 10:50 (`1796615400`), +3.0 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 3,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 20,
  "tz": 25200,
  "samples": [
    [1796612400, 30],
    [1796613000, 30],
    [1796613600, 30],
    [1796614200, 30],
    [1796614800, 30],
    [1796615400, 30]
  ]
}
```

### N1-4: battery not read (null): state kept

- Expected pop-up: **None**
- Expected log: `6/6 new reading(s) saved`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | null (not read) |
| Sample 1: time, water level | 07/12/2026 11:00 (`1796616000`), +3.0 cm |
| Sample 2: time, water level | 07/12/2026 11:10 (`1796616600`), +3.0 cm |
| Sample 3: time, water level | 07/12/2026 11:20 (`1796617200`), +3.0 cm |
| Sample 4: time, water level | 07/12/2026 11:30 (`1796617800`), +3.0 cm |
| Sample 5: time, water level | 07/12/2026 11:40 (`1796618400`), +3.0 cm |
| Sample 6: time, water level | 07/12/2026 11:50 (`1796619000`), +3.0 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 4,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": null,
  "tz": 25200,
  "samples": [
    [1796616000, 30],
    [1796616600, 30],
    [1796617200, 30],
    [1796617800, 30],
    [1796618400, 30],
    [1796619000, 30]
  ]
}
```

### N1-5: charged: alert re-armed

- Expected pop-up: **None**
- Expected log: `6/6 new reading(s) saved`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 85 % |
| Sample 1: time, water level | 07/12/2026 12:00 (`1796619600`), +3.0 cm |
| Sample 2: time, water level | 07/12/2026 12:10 (`1796620200`), +3.0 cm |
| Sample 3: time, water level | 07/12/2026 12:20 (`1796620800`), +3.0 cm |
| Sample 4: time, water level | 07/12/2026 12:30 (`1796621400`), +3.0 cm |
| Sample 5: time, water level | 07/12/2026 12:40 (`1796622000`), +3.0 cm |
| Sample 6: time, water level | 07/12/2026 12:50 (`1796622600`), +3.0 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 5,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 85,
  "tz": 25200,
  "samples": [
    [1796619600, 30],
    [1796620200, 30],
    [1796620800, 30],
    [1796621400, 30],
    [1796622000, 30],
    [1796622600, 30]
  ]
}
```

### N1-6: low again after recovery (lowest value)

- Expected pop-up: **Yes:** Low battery — *Paddy "…": sensor NODE-0001 battery is 0%. Please charge it.*
- Expected log: `6/6 new reading(s) saved, alert sent: low_battery`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 0 % |
| Sample 1: time, water level | 07/12/2026 13:00 (`1796623200`), +3.0 cm |
| Sample 2: time, water level | 07/12/2026 13:10 (`1796623800`), +3.0 cm |
| Sample 3: time, water level | 07/12/2026 13:20 (`1796624400`), +3.0 cm |
| Sample 4: time, water level | 07/12/2026 13:30 (`1796625000`), +3.0 cm |
| Sample 5: time, water level | 07/12/2026 13:40 (`1796625600`), +3.0 cm |
| Sample 6: time, water level | 07/12/2026 13:50 (`1796626200`), +3.0 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 6,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 0,
  "tz": 25200,
  "samples": [
    [1796623200, 30],
    [1796623800, 30],
    [1796624400, 30],
    [1796625000, 30],
    [1796625600, 30],
    [1796626200, 30]
  ]
}
```

### N1-7: charged (highest value)

- Expected pop-up: **None**
- Expected log: `6/6 new reading(s) saved`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 100 % |
| Sample 1: time, water level | 07/12/2026 14:00 (`1796626800`), +3.0 cm |
| Sample 2: time, water level | 07/12/2026 14:10 (`1796627400`), +3.0 cm |
| Sample 3: time, water level | 07/12/2026 14:20 (`1796628000`), +3.0 cm |
| Sample 4: time, water level | 07/12/2026 14:30 (`1796628600`), +3.0 cm |
| Sample 5: time, water level | 07/12/2026 14:40 (`1796629200`), +3.0 cm |
| Sample 6: time, water level | 07/12/2026 14:50 (`1796629800`), +3.0 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 7,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 100,
  "tz": 25200,
  "samples": [
    [1796626800, 30],
    [1796627400, 30],
    [1796628000, 30],
    [1796628600, 30],
    [1796629200, 30],
    [1796629800, 30]
  ]
}
```

## 4. Notification 02: pump water in (alert when water level ≤ −14 cm)

### N2-1: last sample -13.9 cm > -14 (just above the boundary)

- Expected pop-up: **None**
- Expected log: `6/6 new reading(s) saved`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 90 % |
| Sample 1: time, water level | 07/12/2026 15:00 (`1796630400`), -8.9 cm |
| Sample 2: time, water level | 07/12/2026 15:10 (`1796631000`), -9.9 cm |
| Sample 3: time, water level | 07/12/2026 15:20 (`1796631600`), -10.9 cm |
| Sample 4: time, water level | 07/12/2026 15:30 (`1796632200`), -11.9 cm |
| Sample 5: time, water level | 07/12/2026 15:40 (`1796632800`), -12.9 cm |
| Sample 6: time, water level | 07/12/2026 15:50 (`1796633400`), -13.9 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 8,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 90,
  "tz": 25200,
  "samples": [
    [1796630400, -89],
    [1796631000, -99],
    [1796631600, -109],
    [1796632200, -119],
    [1796632800, -129],
    [1796633400, -139]
  ]
}
```

### N2-2: last sample -14.0 cm <= -14 (boundary)

- Expected pop-up: **Yes:** Pump water in — *Paddy "…": water is 14.0 cm below the soil. Pump water in.*
- Expected log: `6/6 new reading(s) saved, alert sent: pump_water`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 90 % |
| Sample 1: time, water level | 07/12/2026 16:00 (`1796634000`), -9.0 cm |
| Sample 2: time, water level | 07/12/2026 16:10 (`1796634600`), -10.0 cm |
| Sample 3: time, water level | 07/12/2026 16:20 (`1796635200`), -11.0 cm |
| Sample 4: time, water level | 07/12/2026 16:30 (`1796635800`), -12.0 cm |
| Sample 5: time, water level | 07/12/2026 16:40 (`1796636400`), -13.0 cm |
| Sample 6: time, water level | 07/12/2026 16:50 (`1796637000`), -14.0 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 9,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 90,
  "tz": 25200,
  "samples": [
    [1796634000, -90],
    [1796634600, -100],
    [1796635200, -110],
    [1796635800, -120],
    [1796636400, -130],
    [1796637000, -140]
  ]
}
```

### N2-3: still too low: alerted again (every packet while ≤ −14 cm)

- Expected pop-up: **Yes:** Pump water in — *Paddy "…": water is 15.0 cm below the soil. Pump water in.*
- Expected log: `6/6 new reading(s) saved, alert sent: pump_water`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 90 % |
| Sample 1: time, water level | 07/12/2026 17:00 (`1796637600`), -10.0 cm |
| Sample 2: time, water level | 07/12/2026 17:10 (`1796638200`), -11.0 cm |
| Sample 3: time, water level | 07/12/2026 17:20 (`1796638800`), -12.0 cm |
| Sample 4: time, water level | 07/12/2026 17:30 (`1796639400`), -13.0 cm |
| Sample 5: time, water level | 07/12/2026 17:40 (`1796640000`), -14.0 cm |
| Sample 6: time, water level | 07/12/2026 17:50 (`1796640600`), -15.0 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 10,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 90,
  "tz": 25200,
  "samples": [
    [1796637600, -100],
    [1796638200, -110],
    [1796638800, -120],
    [1796639400, -130],
    [1796640000, -140],
    [1796640600, -150]
  ]
}
```

### N2-4: no echo in the whole packet: state kept

- Expected pop-up: **None**
- Expected log: `6/6 new reading(s) saved`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 90 % |
| Sample 1: time, water level | 07/12/2026 18:00 (`1796641200`), null (no echo) |
| Sample 2: time, water level | 07/12/2026 18:10 (`1796641800`), null (no echo) |
| Sample 3: time, water level | 07/12/2026 18:20 (`1796642400`), null (no echo) |
| Sample 4: time, water level | 07/12/2026 18:30 (`1796643000`), null (no echo) |
| Sample 5: time, water level | 07/12/2026 18:40 (`1796643600`), null (no echo) |
| Sample 6: time, water level | 07/12/2026 18:50 (`1796644200`), null (no echo) |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 11,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 90,
  "tz": 25200,
  "samples": [
    [1796641200, null],
    [1796641800, null],
    [1796642400, null],
    [1796643000, null],
    [1796643600, null],
    [1796644200, null]
  ]
}
```

### N2-5: water pumped in (+5.0 cm): alert re-armed

- Expected pop-up: **None**
- Expected log: `6/6 new reading(s) saved`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 90 % |
| Sample 1: time, water level | 07/12/2026 19:00 (`1796644800`), +10.0 cm |
| Sample 2: time, water level | 07/12/2026 19:10 (`1796645400`), +9.0 cm |
| Sample 3: time, water level | 07/12/2026 19:20 (`1796646000`), +8.0 cm |
| Sample 4: time, water level | 07/12/2026 19:30 (`1796646600`), +7.0 cm |
| Sample 5: time, water level | 07/12/2026 19:40 (`1796647200`), +6.0 cm |
| Sample 6: time, water level | 07/12/2026 19:50 (`1796647800`), +5.0 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 12,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 90,
  "tz": 25200,
  "samples": [
    [1796644800, 100],
    [1796645400, 90],
    [1796646000, 80],
    [1796646600, 70],
    [1796647200, 60],
    [1796647800, 50]
  ]
}
```

### N2-6: low again after recovery

- Expected pop-up: **Yes:** Pump water in — *Paddy "…": water is 14.5 cm below the soil. Pump water in.*
- Expected log: `6/6 new reading(s) saved, alert sent: pump_water`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 90 % |
| Sample 1: time, water level | 07/12/2026 20:00 (`1796648400`), -9.5 cm |
| Sample 2: time, water level | 07/12/2026 20:10 (`1796649000`), -10.5 cm |
| Sample 3: time, water level | 07/12/2026 20:20 (`1796649600`), -11.5 cm |
| Sample 4: time, water level | 07/12/2026 20:30 (`1796650200`), -12.5 cm |
| Sample 5: time, water level | 07/12/2026 20:40 (`1796650800`), -13.5 cm |
| Sample 6: time, water level | 07/12/2026 20:50 (`1796651400`), -14.5 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 13,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 90,
  "tz": 25200,
  "samples": [
    [1796648400, -95],
    [1796649000, -105],
    [1796649600, -115],
    [1796650200, -125],
    [1796650800, -135],
    [1796651400, -145]
  ]
}
```

### N2-7: water back (+15.0 cm)

- Expected pop-up: **None**
- Expected log: `6/6 new reading(s) saved`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 90 % |
| Sample 1: time, water level | 07/12/2026 21:00 (`1796652000`), +20.0 cm |
| Sample 2: time, water level | 07/12/2026 21:10 (`1796652600`), +19.0 cm |
| Sample 3: time, water level | 07/12/2026 21:20 (`1796653200`), +18.0 cm |
| Sample 4: time, water level | 07/12/2026 21:30 (`1796653800`), +17.0 cm |
| Sample 5: time, water level | 07/12/2026 21:40 (`1796654400`), +16.0 cm |
| Sample 6: time, water level | 07/12/2026 21:50 (`1796655000`), +15.0 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 14,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 90,
  "tz": 25200,
  "samples": [
    [1796652000, 200],
    [1796652600, 190],
    [1796653200, 180],
    [1796653800, 170],
    [1796654400, 160],
    [1796655000, 150]
  ]
}
```

## 5. Both in one packet, and a resent packet

### B-1: battery 25 % and water -14.8 cm in one packet

- Expected pop-up: **Yes:** Low battery + Pump water in — *battery is 25% … and … water is 14.8 cm below the soil …*
- Expected log: `6/6 new reading(s) saved, alert sent: low_battery, pump_water`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 25 % |
| Sample 1: time, water level | 07/12/2026 22:00 (`1796655600`), -9.8 cm |
| Sample 2: time, water level | 07/12/2026 22:10 (`1796656200`), -10.8 cm |
| Sample 3: time, water level | 07/12/2026 22:20 (`1796656800`), -11.8 cm |
| Sample 4: time, water level | 07/12/2026 22:30 (`1796657400`), -12.8 cm |
| Sample 5: time, water level | 07/12/2026 22:40 (`1796658000`), -13.8 cm |
| Sample 6: time, water level | 07/12/2026 22:50 (`1796658600`), -14.8 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 15,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 25,
  "tz": 25200,
  "samples": [
    [1796655600, -98],
    [1796656200, -108],
    [1796656800, -118],
    [1796657400, -128],
    [1796658000, -138],
    [1796658600, -148]
  ]
}
```

### B-2: both recovered

- Expected pop-up: **None**
- Expected log: `6/6 new reading(s) saved`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 90 % |
| Sample 1: time, water level | 07/12/2026 23:00 (`1796659200`), +7.0 cm |
| Sample 2: time, water level | 07/12/2026 23:10 (`1796659800`), +6.0 cm |
| Sample 3: time, water level | 07/12/2026 23:20 (`1796660400`), +5.0 cm |
| Sample 4: time, water level | 07/12/2026 23:30 (`1796661000`), +4.0 cm |
| Sample 5: time, water level | 07/12/2026 23:40 (`1796661600`), +3.0 cm |
| Sample 6: time, water level | 07/12/2026 23:50 (`1796662200`), +2.0 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 16,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 90,
  "tz": 25200,
  "samples": [
    [1796659200, 70],
    [1796659800, 60],
    [1796660400, 50],
    [1796661000, 40],
    [1796661600, 30],
    [1796662200, 20]
  ]
}
```

### B-3: B-1 sent again by the gateway (same seq and times): nothing new saved

- Expected pop-up: **None**
- Expected log: `0/6 new reading(s) saved`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 25 % |
| Sample 1: time, water level | 07/12/2026 22:00 (`1796655600`), -9.8 cm |
| Sample 2: time, water level | 07/12/2026 22:10 (`1796656200`), -10.8 cm |
| Sample 3: time, water level | 07/12/2026 22:20 (`1796656800`), -11.8 cm |
| Sample 4: time, water level | 07/12/2026 22:30 (`1796657400`), -12.8 cm |
| Sample 5: time, water level | 07/12/2026 22:40 (`1796658000`), -13.8 cm |
| Sample 6: time, water level | 07/12/2026 22:50 (`1796658600`), -14.8 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 15,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 25,
  "tz": 25200,
  "samples": [
    [1796655600, -98],
    [1796656200, -108],
    [1796656800, -118],
    [1796657400, -128],
    [1796658000, -138],
    [1796658600, -148]
  ]
}
```

## 6. Packets the bridge rejects or corrects (no pop-up)

### E-1: node 99 is not registered: packet skipped

- Expected pop-up: **None**
- Expected log: ``NODE-0099 is not registered in `devices` … 6 reading(s) skipped``

| Field | Value |
|---|---|
| Device ID (`node`) | 99 → `NODE-0099` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 10 % |
| Sample 1: time, water level | 08/12/2026 00:00 (`1796662800`), +3.0 cm |
| Sample 2: time, water level | 08/12/2026 00:10 (`1796663400`), +3.0 cm |
| Sample 3: time, water level | 08/12/2026 00:20 (`1796664000`), +3.0 cm |
| Sample 4: time, water level | 08/12/2026 00:30 (`1796664600`), +3.0 cm |
| Sample 5: time, water level | 08/12/2026 00:40 (`1796665200`), +3.0 cm |
| Sample 6: time, water level | 08/12/2026 00:50 (`1796665800`), +3.0 cm |

```json
{
  "gw": "GW-01",
  "node": 99,
  "seq": 17,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 10,
  "tz": 25200,
  "samples": [
    [1796662800, 30],
    [1796663400, 30],
    [1796664000, 30],
    [1796664600, 30],
    [1796665200, 30],
    [1796665800, 30]
  ]
}
```

### E-2: bat 255 = 'battery unknown' (out of 0-100): battery ignored

- Expected pop-up: **None**
- Expected log: `battery 255 % out of range, ignored`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 255 % |
| Sample 1: time, water level | 08/12/2026 01:00 (`1796666400`), +3.0 cm |
| Sample 2: time, water level | 08/12/2026 01:10 (`1796667000`), +3.0 cm |
| Sample 3: time, water level | 08/12/2026 01:20 (`1796667600`), +3.0 cm |
| Sample 4: time, water level | 08/12/2026 01:30 (`1796668200`), +3.0 cm |
| Sample 5: time, water level | 08/12/2026 01:40 (`1796668800`), +3.0 cm |
| Sample 6: time, water level | 08/12/2026 01:50 (`1796669400`), +3.0 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 18,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 255,
  "tz": 25200,
  "samples": [
    [1796666400, 30],
    [1796667000, 30],
    [1796667600, 30],
    [1796668200, 30],
    [1796668800, 30],
    [1796669400, 30]
  ]
}
```

### E-3: -150.0 cm is outside -100..100 cm: saved as 'no reading'

- Expected pop-up: **None**
- Expected log: `NODE-0001: level -150.0 cm out of range, stored as no reading`

| Field | Value |
|---|---|
| Device ID (`node`) | 1 → `NODE-0001` |
| GPS (`lat`, `lon`) | 14.474418, 100.117302 |
| Battery (`bat`) | 90 % |
| Sample 1: time, water level | 08/12/2026 02:00 (`1796670000`), +3.0 cm |
| Sample 2: time, water level | 08/12/2026 02:10 (`1796670600`), +3.0 cm |
| Sample 3: time, water level | 08/12/2026 02:20 (`1796671200`), +3.0 cm |
| Sample 4: time, water level | 08/12/2026 02:30 (`1796671800`), +3.0 cm |
| Sample 5: time, water level | 08/12/2026 02:40 (`1796672400`), +3.0 cm |
| Sample 6: time, water level | 08/12/2026 02:50 (`1796673000`), -150.0 cm |

```json
{
  "gw": "GW-01",
  "node": 1,
  "seq": 19,
  "lat": 14.474418,
  "lon": 100.117302,
  "bat": 90,
  "tz": 25200,
  "samples": [
    [1796670000, 30],
    [1796670600, 30],
    [1796671200, 30],
    [1796671800, 30],
    [1796672400, 30],
    [1796673000, -1500]
  ]
}
```

### E-4: not valid JSON

- Packet: `{"node": 1, "samples": [` (cut off)
- Expected pop-up: **None**
- Expected log: `bad message on carboncrops/gw/GW-01/water: …`

## 7. Where else to check

- **Notification history:** each alert is a row in `notifications`; `status` is `sent`
  (reached a device) or `failed` (no device with notifications on):

  ```bash
  docker compose exec db mysql -ucarboncrops -pcarboncrops carboncrops     -e "SELECT created_at, notif_type, status, message FROM notifications ORDER BY created_at DESC LIMIT 10;"
  ```

- **Web app:** the paddy shows the battery % and the water chart of the packets you sent,
  and its GPS position (14.474418, 100.117302).

## 8. Result sheet (for the report)

| # | Expected pop-up | Pop-up seen (Yes/No) | Bridge log OK | `notifications.status` | Pass |
|---|---|---|---|---|---|
| N1-1 | No | | | – | |
| N1-2 | Yes | | | sent | |
| N1-3 | No | | | – | |
| N1-4 | No | | | – | |
| N1-5 | No | | | – | |
| N1-6 | Yes | | | sent | |
| N1-7 | No | | | – | |
| N2-1 | No | | | – | |
| N2-2 | Yes | | | sent | |
| N2-3 | Yes | | | sent | |
| N2-4 | No | | | – | |
| N2-5 | No | | | – | |
| N2-6 | Yes | | | sent | |
| N2-7 | No | | | – | |
| B-1 | Yes ×2 | | | sent ×2 | |
| B-2 | No | | | – | |
| B-3 | No | | | – | |
| E-1 | No | | | – | |
| E-2 | No | | | – | |
| E-3 | No | | | – | |
| E-4 | No | | | – | |

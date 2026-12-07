#pragma once
// =============================================================================
//  NodeConfig.h — identity, position and reporting interval of this node
// =============================================================================
#include <Arduino.h>

// Unique per sensor node. The gateway uses it to tell nodes apart.
#define NODE_ID  1

// ---- Position / clock -----------------------------------------------------------
// Position comes from the GPS module (Gps.h), time from the DS3231 (Rtc.h),
// which every GPS fix corrects. Both are stored and sent in UTC; this offset is
// only used for the serial log.
#define LOCAL_UTC_OFFSET_S  (7 * 3600)   // Thailand, UTC+7

// 1 = on power-on/reset, set the DS3231 to the firmware build time (the PC's
// local time when you pressed Upload, ~20-30 s early). Use it once when the
// DS3231 is wrong and there is no GPS fix: upload with 1, let it start once,
// then upload again with 0 (with 1, every reset would set it back to the build time).
#define RTC_SET_FROM_BUILD_TIME  0

// ---- Dummy data (LoRa link test) -------------------------------------------------
// true: skip the ultrasonic sensor and send these fixed water levels (one per
// sample, repeating), so only the E220 link is being tested. Timestamps still
// come from the clock (Rtc.h). false: real ultrasonic readings.
#define USE_DUMMY_DATA  false

// Dummy water levels [mm]: + above soil, - below soil
// (A list can't be a #define, so this one stays a constexpr array.)
constexpr int16_t DUMMY_WATER_LEVEL_MM[] = {
    -61, -64, -64, -97, -89, -86, -73, -77, -70, -66};
#define DUMMY_WATER_LEVEL_COUNT \
    (sizeof(DUMMY_WATER_LEVEL_MM) / sizeof(DUMMY_WATER_LEVEL_MM[0]))

// Measurement and send timing: see AppConfig.h

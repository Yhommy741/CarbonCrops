#pragma once
// =============================================================================
//  Rtc.h — real-time clock (time of each sample)
//
//  DS3231 / DS3231M (DS3231MZ+) on I2C (PIN_RTC_SDA / PIN_RTC_SCL, PinConfig.h), kept in UTC and
//  running from its coin cell while the node sleeps. On every wake the ESP32
//  system clock is set from the DS3231, so the ESP32's own drift doesn't count.
//  Each GPS fix corrects the DS3231 (rtcSyncFromGps), so it never needs to be
//  set by hand.
//
//  If the DS3231 is missing or has lost its time (OSF flag, e.g. flat coin
//  cell), the clock starts from the firmware build time on power-on until the
//  first GPS fix sets it.
// =============================================================================
#include <Arduino.h>
#include <time.h>

// Start I2C and set the system clock from the DS3231. Call once per wake.
void rtcBegin();

// Current time, seconds since 1970-01-01 UTC
time_t rtcNow();

// true if the time came from the DS3231 or a GPS fix (not the build time)
bool rtcIsValid();

// Set the DS3231 and the system clock from a GPS time, if they differ by
// more than RTC_SYNC_TOLERANCE_S or the clock is not valid yet.
void rtcSyncFromGps(time_t utc);

// ---- Alarm wake-up (Alarm 1 -> INT/SQW pin PIN_RTC_SQW, active LOW) ---------
// Program Alarm 1 to fire at utc (exact second) and clear any old alarm, so
// INT/SQW goes HIGH now and LOW at utc. Returns false if the DS3231 doesn't answer.
bool rtcSetAlarm(time_t utc);

// Clear the alarm flag (releases INT/SQW). rtcBegin() does this on every wake.
void rtcClearAlarm();

// "YYYY-MM-DD HH:MM:SS" in local time (LOCAL_UTC_OFFSET_S, NodeConfig.h)
void rtcFormatLocal(time_t utc, char *buf, size_t len);

// UTC civil date/time -> seconds since 1970-01-01 (no time zone involved)
time_t rtcMakeUtc(int year, int month, int day, int hh, int mm, int ss);

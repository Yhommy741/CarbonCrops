#pragma once
// =============================================================================
//  AppConfig.h — timing of the measurement sequence (run by src/App.cpp)
//
//  The node deep-sleeps between samples. Each wake takes one sample; the
//  wake that fills the packet also reads GPS and sends it:
//
//      wake 1 .. N-1   read RTC -> ultrasonic x APP_ULTRASONIC_READS -> filter
//                      -> deep sleep
//      wake N          GPS + LoRa on -> wait for a GPS fix
//                      -> read RTC -> ultrasonic -> filter
//                      -> send packet [GPS] { [time][water level] x N }
//                      -> deep sleep
//
//  N = APP_SAMPLES_PER_PACKET. One wake every APP_SAMPLE_INTERVAL_MS.
//  With the defaults: one sample every 10 min, one packet every hour.
// =============================================================================
#include <Arduino.h>
#include "CarbonCropPacket.h"
#include "Filter.h"
#include "HCSR04.h"

// ---- Bench test ---------------------------------------------------------------
// 1 = quick test of the full packet: 6 samples, a wake every 6 s (a packet
//     every 36 s), GPS wait 1 s (usually no fix -> sent with 0, 0), fewer
//     ultrasonic readings.
// 0 = field settings below.
#define APP_BENCH_TEST  1

// ---- Sampling ---------------------------------------------------------------
// Samples per packet (1..ccp::MAX_SAMPLES = 10); the last one also sends
#if APP_BENCH_TEST
#define APP_SAMPLES_PER_PACKET  6
#else
#define APP_SAMPLES_PER_PACKET  6
#endif

// Time between wakes [ms]. The DS3231 alarm wakes the node on clock times
// that are a multiple of this (10 min: xx:00, xx:10, xx:20 ...). Use a whole
// number of seconds that divides 1 h evenly so the times line up every hour.
// Must be longer than APP_MAX_AWAKE_MS.
#if APP_BENCH_TEST
#define APP_SAMPLE_INTERVAL_MS  (6UL * 1000UL)           // 6 s
#else
#define APP_SAMPLE_INTERVAL_MS  (10UL * 60UL * 1000UL)   // 10 min
#endif

// Shortest deep sleep [ms]. If the next slot is closer than this, the node
// sleeps to the slot after it.
#define APP_MIN_SLEEP_MS  1000UL

// ---- Wake-up ------------------------------------------------------------------
// The DS3231 alarm wakes the node (PIN_RTC_SQW, ext0). The ESP32 timer is set
// this much later as a backup, in case the alarm doesn't come [ms].
#define APP_RTC_WAKE_BACKUP_MS  30000UL
// Without a valid RTC time (no DS3231, or time lost and no GPS fix yet) the
// ESP32 timer alone wakes the node, APP_SAMPLE_INTERVAL_MS after the last wake.

// ---- GPS (sending wake only) ------------------------------------------------
// Longest wait for a GPS fix [ms]. The GPS is unpowered while asleep, so each
// send is a warm start (a few s with the module's backup cell) or a cold start
// (~30 s, longer under a roof or trees). No fix in time = packet sent with 0, 0.
#if APP_BENCH_TEST
#define APP_GPS_TIMEOUT_MS  1000UL
#else
#define APP_GPS_TIMEOUT_MS  60000UL
#endif

// ---- Fault protection ---------------------------------------------------------
// Longest time one wake may take [ms]. Past this the state machine is stopped
// and the node goes to sleep (the samples already taken are kept). Must cover
// the sending wake: GPS timeout + ultrasonic + LoRa start/send.
#if APP_BENCH_TEST
#define APP_MAX_AWAKE_MS  5000UL
#else
#define APP_MAX_AWAKE_MS  120000UL
#endif

// Hardware task watchdog [s]: if loop() doesn't come round for this long (a
// call that hangs: I2C, UART, ...), the ESP32 resets. After such a reset the
// node skips that wake and sleeps to the next slot, so a fault that repeats
// can't keep it awake. Must be longer than the longest blocking call
// (E220 send: up to 6 s).
#define APP_WDT_TIMEOUT_S  15

// ---- Ultrasonic readings per sample -----------------------------------------
// One sample = APP_ULTRASONIC_READS single readings, filtered into one water level
#if APP_BENCH_TEST
#define APP_ULTRASONIC_READS             3
#define APP_ULTRASONIC_READ_INTERVAL_MS  100UL   // between readings
#else
#define APP_ULTRASONIC_READS             10
#define APP_ULTRASONIC_READ_INTERVAL_MS  500UL   // between readings
#endif

// ---- Filtering the readings of one sample (Filter.h) ------------------------
// Mean, Median (robust against single bad echoes) or TrimmedMean
#define APP_ULTRASONIC_FILTER      FilterType::Mean
#define APP_ULTRASONIC_TRIM_COUNT  2   // TrimmedMean only: readings dropped at each end
// Fewest valid readings for a usable sample; fewer = sent as "no reading"
#if APP_BENCH_TEST
#define APP_ULTRASONIC_MIN_VALID   2
#else
#define APP_ULTRASONIC_MIN_VALID   5
#endif

// ---- Checks -----------------------------------------------------------------
static_assert(APP_SAMPLES_PER_PACKET >= 1 &&
              APP_SAMPLES_PER_PACKET <= ccp::MAX_SAMPLES,
              "APP_SAMPLES_PER_PACKET must be 1..10 (one LoRa packet)");

static_assert(APP_SAMPLE_INTERVAL_MS % 1000UL == 0,
              "APP_SAMPLE_INTERVAL_MS must be whole seconds (RTC alarm resolution)");

static_assert(APP_ULTRASONIC_READS >= 1 && APP_ULTRASONIC_READS <= FILTER_MAX_VALUES,
              "APP_ULTRASONIC_READS must be 1..FILTER_MAX_VALUES");

static_assert(APP_ULTRASONIC_MIN_VALID >= 1 && APP_ULTRASONIC_MIN_VALID <= APP_ULTRASONIC_READS,
              "APP_ULTRASONIC_MIN_VALID must be 1..APP_ULTRASONIC_READS");

// Time the ultrasonic part of one sample takes (warm-up + readings + ~50 ms margin each)
#define APP_ULTRASONIC_SAMPLE_MS                                              \
    (HCSR04_WARMUP_MS +                                                       \
     (uint32_t)(APP_ULTRASONIC_READS - 1) * APP_ULTRASONIC_READ_INTERVAL_MS + \
     (uint32_t)APP_ULTRASONIC_READS * 50UL)

static_assert(APP_SAMPLE_INTERVAL_MS > APP_ULTRASONIC_SAMPLE_MS + APP_MIN_SLEEP_MS,
              "APP_SAMPLE_INTERVAL_MS is shorter than the ultrasonic readings of one sample");
// Time reserved for the LoRa part of a sending wake (E220 config + send).
// A 56-byte packet at 2.4 kbps takes ~1-1.5 s in all; the field keeps a wide margin.
#if APP_BENCH_TEST
#define APP_LORA_SEND_MS  3000UL
#else
#define APP_LORA_SEND_MS  10000UL
#endif

static_assert(APP_MAX_AWAKE_MS > APP_GPS_TIMEOUT_MS + APP_ULTRASONIC_SAMPLE_MS + APP_LORA_SEND_MS,
              "APP_MAX_AWAKE_MS is shorter than a sending wake (GPS + ultrasonic + LoRa)");

static_assert(APP_MAX_AWAKE_MS < APP_SAMPLE_INTERVAL_MS,
              "APP_MAX_AWAKE_MS must be shorter than APP_SAMPLE_INTERVAL_MS");

static_assert(APP_WDT_TIMEOUT_S >= 8,
              "APP_WDT_TIMEOUT_S must be longer than the E220 send (6 s)");

// The sending wake also waits up to APP_GPS_TIMEOUT_MS for a fix. If it runs
// past the next slot, that slot is skipped.

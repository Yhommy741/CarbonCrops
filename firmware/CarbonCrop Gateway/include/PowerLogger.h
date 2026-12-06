#pragma once
// =============================================================================
//  PowerLogger.h — INA219 current/voltage logger (lab test of the sensor node)
//  The sensor node's supply runs through the INA219 (VIN+ -> VIN-); the
//  gateway reads it over I2C every POWERLOG_SAMPLE_MS and
//
//   1. prints one CSV row per POWERLOG_SAMPLES_PER_ROW samples (USB serial):
//          Time_ms,Voltage_V,Current_mA,Power_mW
//      Other gateway log lines don't start with a digit, so the CSV rows are
//      easy to filter out of the serial log.
//   2. adds up the charge [mAh] and energy [mWh] the node used, and every
//      POWERLOG_REPORT_S makes one summary that main.cpp publishes over MQTT
//      (MQTT_TOPIC_POWER) and, if GSHEET_URL is set (Secrets.h), a background
//      task on the other core POSTs to Google Sheets (tools/power_log_sheet.gs),
//      so sampling and LoRa never wait for the slow HTTPS request.
//      Summaries wait in RAM while WiFi/MQTT/internet is down.
//
//  On in the normal gateway build (platformio.ini: -D ENABLE_POWER_LOGGER=1).
//  The INA219 is looked for once at start-up: connect it before powering on.
//  Without it the gateway prints "[PWR] ERROR: INA219 not found" and works as usual.
// =============================================================================
#include <Arduino.h>

#ifndef ENABLE_POWER_LOGGER
#define ENABLE_POWER_LOGGER 0
#endif

// Time between INA219 readings [ms] (100 Hz)
#define POWERLOG_SAMPLE_MS         10
// Readings averaged into one serial CSV row (10 x 10 ms = one row per 100 ms)
#define POWERLOG_SAMPLES_PER_ROW   10
// One summary (mAh, mWh, ...) per this many seconds. 3600 = one per hour.
// For a quick check, build with -D POWERLOG_REPORT_S=60.
#ifndef POWERLOG_REPORT_S
#define POWERLOG_REPORT_S          3600
#endif
// Summaries kept while WiFi/MQTT/internet is down, per destination (MQTT and
// Google Sheets each); oldest dropped when full. 360 = 6 h at one per minute.
#define POWERLOG_QUEUE_SIZE        360
// Google Sheets: wait this long after a failed upload before trying again [ms]
#define POWERLOG_GSHEET_RETRY_MS   30000UL

namespace powerlog {
// false = INA219 not found; the gateway keeps running without power logging
bool begin();
// Call every loop(). Non-blocking: takes one sample every POWERLOG_SAMPLE_MS.
void update();
// Oldest summary waiting to be published, as JSON. false = nothing waiting.
//   {"gw":"GW-01","boot":123456,"idx":3,"dur_s":3600,"age_s":12,"n":359990,
//    "mAh":1.234,"mWh":4.567,"avg_mA":1.234,"min_mA":0.05,"max_mA":131.2,
//    "avg_V":3.301,"max_gap_ms":15}
//   boot = random id per gateway start, idx = summary number since that start,
//   age_s = seconds since the summary's period ended (the server works out the
//   end time from it), n = INA219 readings, max_gap_ms = longest time between
//   two readings (> POWERLOG_SAMPLE_MS when the gateway was busy, e.g. MQTT connect)
bool nextReport(char *json, size_t len);
// The summary from nextReport() was published: remove it from the queue
void reportSent();
}

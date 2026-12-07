#pragma once
// =============================================================================
//  PowerLogger.h — INA219 current/voltage logger (lab test of the sensor node)
//  The sensor node's supply runs through the INA219 (VIN+ -> VIN-); the
//  gateway reads it over I2C every POWERLOG_SAMPLE_MS and
//
//   1. low-pass filters voltage and current (first order, time constant
//      POWERLOG_LPF_TAU_MS) to remove the INA219's reading noise;
//   2. adds up the filtered current into the total charge [mAh] since the
//      gateway started (the filter keeps the area, so the total is unchanged);
//   3. prints a CSV row every POWERLOG_CSV_MS on the serial monitor:
//          Time_ms,Voltage_V,Current_mA,Total_mAh
//      Other gateway log lines don't start with a digit, so the CSV rows are
//      easy to filter out of the serial log;
//   4. every POWERLOG_REPORT_S makes one summary (voltage, current, total mAh)
//      that main.cpp publishes over MQTT (MQTT_TOPIC_POWER) and, if GSHEET_URL
//      is set (Secrets.h), a background task on the other core POSTs to Google
//      Sheets (tools/power_log_sheet.gs), so sampling and LoRa never wait for
//      the slow HTTPS request. Summaries wait in RAM while WiFi/internet is down.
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
// Low-pass filter time constant [ms]: 50 ms = cut-off ~3.2 Hz. Removes reading
// noise but keeps the shape of the node's wake and LoRa send pulses (100s of ms).
#define POWERLOG_LPF_TAU_MS        50
// One serial CSV row per this many ms
#define POWERLOG_CSV_MS            100
// One summary per this many seconds. 60 = one per minute (set in platformio.ini).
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
//   {"gw":"GW-01","boot":123456,"idx":3,"age_s":2,"V":3.301,"mA":1.234,"total_mAh":0.0823}
//   V, mA     = filtered voltage and current, averaged over the summary period
//   total_mAh = charge since the gateway started (resets when it restarts)
//   boot      = random id per gateway start, idx = summary number since that start
//   age_s     = seconds since the period ended (the gateway has no clock; the
//               server and Google Sheets work out the end time from it)
bool nextReport(char *json, size_t len);
// The summary from nextReport() was published: remove it from the queue
void reportSent();
}

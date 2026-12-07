#include "PowerLogger.h"

#if ENABLE_POWER_LOGGER

#include <Adafruit_INA219.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <Wire.h>

#include "NetConfig.h"
#include "PinConfig.h"

#ifndef GSHEET_URL
#define GSHEET_URL ""   // older Secrets.h without it: Google Sheets off
#endif

namespace {
Adafruit_INA219 *ina = nullptr;   // created at the address found on the bus
bool     enabled      = false;
uint32_t startMs      = 0;
uint32_t nextSampleMs = 0;
uint32_t nextCsvMs    = 0;

// ---- low-pass filter + total charge ----
bool     havePrev = false;
uint32_t prevUs   = 0;
float    vF = 0, iF = 0;        // filtered voltage [V] and current [mA]
double   totalMAs = 0;          // charge since start [mA*s]

// ---- current summary period: time integrals for the averages ----
uint32_t periodStartMs = 0;
double   periodVs  = 0;         // [V*s]
double   periodMAs = 0;         // [mA*s]
double   periodS   = 0;         // [s]

// ---- finished summaries waiting for MQTT (ring buffer, loop task only) ----
struct Report {
    uint32_t idx, endMs;
    float    v, mA, totalMAh;
};
Report   queue[POWERLOG_QUEUE_SIZE];
uint16_t qHead = 0, qCount = 0;
uint32_t nextIdx = 0;
uint32_t bootId  = 0;

// ---- Google Sheets: summaries go through a FreeRTOS queue to their own task ----
QueueHandle_t sheetQueue = nullptr;

size_t reportJson(const Report &r, char *json, size_t len) {
    int n = snprintf(json, len,
                     "{\"gw\":\"%s\",\"boot\":%lu,\"idx\":%lu,\"age_s\":%lu,"
                     "\"V\":%.3f,\"mA\":%.4f,\"total_mAh\":%.5f}",
                     GATEWAY_ID, (unsigned long)bootId, (unsigned long)r.idx,
                     (unsigned long)((millis() - r.endMs) / 1000), r.v, r.mA, r.totalMAh);
    return (n > 0 && (size_t)n < len) ? (size_t)n : 0;
}

// One HTTPS POST to the Apps Script web app. Apps Script answers 302 (redirect to
// the result) after the script has run, so 200 and 302 both mean "stored".
bool postToSheet(const char *json) {
    WiFiClientSecure tls;
    tls.setInsecure();   // lab test: no certificate check
    HTTPClient http;
    http.setTimeout(15000);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    if (!http.begin(tls, GSHEET_URL)) return false;
    http.addHeader("Content-Type", "application/json");
    int code = http.POST((uint8_t *)json, strlen(json));
    http.end();
    if (code == 200 || code == 302) return true;
    Serial.printf("[PWR] Google Sheets upload failed (HTTP %d), retry in %lu s\n", code,
                  (unsigned long)(POWERLOG_GSHEET_RETRY_MS / 1000));
    return false;
}

// Runs on core 0 (loop() is on core 1): the slow HTTPS request never blocks
// sampling or LoRa. A summary leaves the queue only once it is stored.
void sheetTask(void *) {
    char json[200];
    Report r;
    for (;;) {
        if (xQueuePeek(sheetQueue, &r, portMAX_DELAY) != pdTRUE) continue;
        if (WiFi.status() != WL_CONNECTED || !reportJson(r, json, sizeof(json))) {
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }
        if (postToSheet(json)) {
            xQueueReceive(sheetQueue, &r, 0);
            Serial.printf("[PWR] summary #%lu sent to Google Sheets (%u waiting)\n",
                          (unsigned long)r.idx, (unsigned)uxQueueMessagesWaiting(sheetQueue));
        } else {
            vTaskDelay(pdMS_TO_TICKS(POWERLOG_GSHEET_RETRY_MS));
        }
    }
}

void closePeriod(uint32_t nowMs) {
    Report r;
    r.idx      = nextIdx++;
    r.endMs    = nowMs;
    r.v        = periodS > 0 ? (float)(periodVs / periodS) : vF;
    r.mA       = periodS > 0 ? (float)(periodMAs / periodS) : iF;
    r.totalMAh = (float)(totalMAs / 3600.0);

    if (qCount == POWERLOG_QUEUE_SIZE) {   // full: drop the oldest
        qHead = (qHead + 1) % POWERLOG_QUEUE_SIZE;
        qCount--;
        Serial.println(F("[PWR] MQTT summary queue full, oldest dropped"));
    }
    queue[(qHead + qCount) % POWERLOG_QUEUE_SIZE] = r;
    qCount++;

    if (sheetQueue && xQueueSend(sheetQueue, &r, 0) != pdTRUE) {   // full: drop the oldest
        Report old;
        xQueueReceive(sheetQueue, &old, 0);
        xQueueSend(sheetQueue, &r, 0);
        Serial.println(F("[PWR] Google Sheets queue full, oldest dropped"));
    }

    Serial.printf("[PWR] summary #%lu: %.3f V  %.3f mA  total %.4f mAh\n",
                  (unsigned long)r.idx, r.v, r.mA, r.totalMAh);
    periodStartMs = nowMs;
    periodVs = periodMAs = periodS = 0;
}
}  // namespace

namespace powerlog {

bool begin() {
    Wire.begin(PIN_INA219_SDA, PIN_INA219_SCL);

    // Scan the I2C bus: shows in the log whether the wiring works at all
    uint8_t found = 0, inaAddr = 0;
    Serial.printf("[PWR] I2C scan (SDA %d, SCL %d):", PIN_INA219_SDA, PIN_INA219_SCL);
    for (uint8_t a = 0x08; a < 0x78; a++) {
        Wire.beginTransmission(a);
        if (Wire.endTransmission() != 0) continue;
        Serial.printf(" 0x%02X", a);
        found++;
        // INA219 addresses: 0x40 (default), 0x41, 0x44, 0x45 (A0/A1 jumpers)
        if (!inaAddr && (a == 0x40 || a == 0x41 || a == 0x44 || a == 0x45)) inaAddr = a;
    }
    Serial.println(found ? "" : " nothing found - check SDA/SCL (swapped?), VCC 3V3 and GND");

    if (!inaAddr) {
        Serial.println(F("[PWR] ERROR: INA219 not found - power logging off"));
        return false;
    }
    ina = new Adafruit_INA219(inaAddr);
    if (!ina->begin()) {
        Serial.printf("[PWR] ERROR: INA219 at 0x%02X doesn't answer - power logging off\n", inaAddr);
        return false;
    }
    Serial.printf("[PWR] INA219 found at 0x%02X\n", inaAddr);
    // 0.1 mA resolution, up to 32 V / 2 A (the node peaks above 400 mA: GPS +
    // E220 TX + ESP32 start-up, so the 400 mA range would clip).
    ina->setCalibration_32V_2A();

    bootId = esp_random() % 1000000000UL;
    bool sheet = GSHEET_URL[0] != '\0';
    if (sheet) {
        sheetQueue = xQueueCreate(POWERLOG_QUEUE_SIZE, sizeof(Report));
        if (!sheetQueue || xTaskCreatePinnedToCore(sheetTask, "gsheet", 12288, nullptr, 1,
                                                   nullptr, 0) != pdPASS) {
            Serial.println(F("[PWR] ERROR: no memory for the Google Sheets task"));
            sheet = false;
        }
    }
    Serial.printf("[PWR] logging: low-pass %u ms, CSV every %u ms, summary every %u s over MQTT%s\n",
                  POWERLOG_LPF_TAU_MS, POWERLOG_CSV_MS, POWERLOG_REPORT_S,
                  sheet ? " + Google Sheets" : "");
    Serial.println(F("Time_ms,Voltage_V,Current_mA,Total_mAh"));
    startMs = nextSampleMs = nextCsvMs = periodStartMs = millis();
    enabled = true;
    return true;
}

void update() {
    if (!enabled) return;

    uint32_t now = millis();
    if ((int32_t)(now - nextSampleMs) < 0) return;   // not time yet

    nextSampleMs += POWERLOG_SAMPLE_MS;
    // Fell behind (e.g. an MQTT connect blocked for a few seconds): resync
    if ((int32_t)(now - nextSampleMs) >= 0) nextSampleMs = now + POWERLOG_SAMPLE_MS;

    float v = ina->getBusVoltage_V();
    float i = ina->getCurrent_mA();
    uint32_t us = micros();

    if (!havePrev) {                 // first reading starts the filter
        vF = v;
        iF = i;
        havePrev = true;
        prevUs = us;
        return;
    }

    // First-order low-pass with the real time step: alpha = dt / (tau + dt)
    double dt   = (uint32_t)(us - prevUs) / 1e6;   // [s], wraps correctly
    prevUs      = us;
    float alpha = (float)(dt / (POWERLOG_LPF_TAU_MS / 1000.0 + dt));
    float iPrev = iF, vPrev = vF;
    vF += alpha * (v - vF);
    iF += alpha * (i - iF);

    // Integrals of the filtered signals (trapezoid)
    double dQ = 0.5 * (iPrev + iF) * dt;
    totalMAs  += dQ;
    periodMAs += dQ;
    periodVs  += 0.5 * (vPrev + vF) * dt;
    periodS   += dt;

    if (now - periodStartMs >= (uint32_t)POWERLOG_REPORT_S * 1000UL) closePeriod(now);

    if ((int32_t)(now - nextCsvMs) >= 0) {
        nextCsvMs = now + POWERLOG_CSV_MS;
        Serial.printf("%lu,%.3f,%.2f,%.5f\n", (unsigned long)(now - startMs), vF, iF,
                      totalMAs / 3600.0);
    }
}

bool nextReport(char *json, size_t len) {
    if (!qCount) return false;
    return reportJson(queue[qHead], json, len) > 0;
}

void reportSent() {
    if (!qCount) return;
    qHead = (qHead + 1) % POWERLOG_QUEUE_SIZE;
    qCount--;
}

}  // namespace powerlog

#else

namespace powerlog {
bool begin() { return false; }
void update() {}
bool nextReport(char *, size_t) { return false; }
void reportSent() {}
}

#endif

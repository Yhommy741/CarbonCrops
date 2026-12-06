#include "Radio.h"

#include "E220.h"
#include "LoRaConfig.h"
#include "PinConfig.h"

static E220 lora(Serial2, PIN_E220_TXD, PIN_E220_RXD,
                 PIN_E220_M0, PIN_E220_M1, PIN_E220_AUX);

// Does AUX go LOW within timeoutMs? (the E220 pulls it LOW while busy)
static bool auxGoesLow(uint32_t timeoutMs) {
    uint32_t t = millis();
    while (millis() - t < timeoutMs) {
        if (digitalRead(PIN_E220_AUX) == LOW) return true;
        delayMicroseconds(200);
    }
    return false;
}

// Called only when the module doesn't answer: tells which wire is the problem.
static void radioDiagnose() {
    // 1) Mode pins: change M0/M1 and see whether the module reacts on AUX
    lora.setMode(E220::Normal);
    digitalWrite(PIN_E220_M0, HIGH);
    digitalWrite(PIN_E220_M1, HIGH);
    bool modeReacts = auxGoesLow(100);
    lora.setMode(E220::Normal);

    // 2) UART TX (ESP32 TX2 -> E220 RXD): the module is busy while it receives
    lora.serial().write((uint8_t)0x00);
    lora.serial().flush();
    bool txReaches = auxGoesLow(100);
    lora.waitReady(2000);

    Serial.printf("E220 diag: M0/M1 -> module %s | ESP32 TX -> module %s\n",
                  modeReacts ? "OK (AUX reacted)" : "NO reaction",
                  txReaches  ? "OK (AUX reacted)" : "NO reaction");
}

bool radioBegin() {
    if (!lora.begin()) {
        Serial.println(F("E220: AUX stays LOW - check power and wiring"));
        return false;
    }
    if (!lora.ensureChannel(E220_CHANNEL)) {
        Serial.println(F("E220: no reply to config read/write"));
        Serial.printf("E220 diag: AUX=%d  received %u of 11 bytes:",
                      digitalRead(PIN_E220_AUX), (unsigned)lora.lastRxLen);
        for (size_t i = 0; i < lora.lastRxLen; i++) Serial.printf(" %02X", lora.lastRx[i]);
        Serial.println();
        radioDiagnose();
        return false;
    }
    if (!lora.clearKey()) Serial.println(F("E220: clearing the encryption key failed"));
    // The first frame after configuring goes wrong unless the module has sent once (E220.h)
    if (!lora.kickstart()) Serial.println(F("E220: kickstart send failed"));
    return true;
}

bool radioSend(const void *data, size_t len) {
    return lora.send(data, len);
}

void radioEnd() {
    Serial2.end();
    pinMode(PIN_E220_TXD, INPUT);
    pinMode(PIN_E220_RXD, INPUT);
    pinMode(PIN_E220_M0,  INPUT);
    pinMode(PIN_E220_M1,  INPUT);
    pinMode(PIN_E220_AUX, INPUT);
}

// E220 wiring / UART diagnostic. Build + upload:  pio run -e e220diag -t upload
// Then open the monitor (115200). Does not touch the module's saved settings.
//
// 1. Shows AUX in each M0/M1 mode (AUX should be HIGH when idle).
// 2. Sends the "read config" command (C1 00 08) in config mode, trying
//    normal + swapped RX/TX pins, and normal + swapped M0/M1, at every baud.
//    Prints every byte that comes back.
#include <Arduino.h>
#include "PinConfig.h"

static const uint32_t kBauds[] = {9600, 1200, 2400, 4800, 19200, 38400, 57600, 115200};

static void setPins(uint8_t m0, uint8_t m1, bool m0High, bool m1High) {
    digitalWrite(m0, m0High ? HIGH : LOW);
    digitalWrite(m1, m1High ? HIGH : LOW);
    delay(100);
}

static void auxReport() {
    Serial.println(F("--- AUX level per mode (1 = HIGH = ready) ---"));
    pinMode(PIN_E220_M0, OUTPUT);
    pinMode(PIN_E220_M1, OUTPUT);
    pinMode(PIN_E220_AUX, INPUT_PULLDOWN);   // GPIO34 has no internal pull, so this is a no-op there
    const char *names[] = {"normal  M0=0 M1=0", "WOR-TX  M0=1 M1=0",
                           "WOR-RX  M0=0 M1=1", "config  M0=1 M1=1"};
    for (int m = 0; m < 4; m++) {
        setPins(PIN_E220_M0, PIN_E220_M1, m & 1, m & 2);
        Serial.printf("  %s : AUX=%d\n", names[m], digitalRead(PIN_E220_AUX));
    }
}

// Returns true if a valid C1 00 08 reply arrived
static bool tryRead(int rxPin, int txPin, uint8_t m0, uint8_t m1, uint32_t baud) {
    Serial2.end();
    pinMode(m0, OUTPUT);
    pinMode(m1, OUTPUT);
    setPins(m0, m1, true, true);   // config mode
    Serial2.begin(baud, SERIAL_8N1, rxPin, txPin);
    delay(50);
    while (Serial2.available()) Serial2.read();

    const uint8_t cmd[] = {0xC1, 0x00, 0x08};
    Serial2.write(cmd, sizeof(cmd));
    Serial2.flush();

    uint8_t resp[32];
    size_t n = 0;
    uint32_t t = millis();
    while (millis() - t < 400 && n < sizeof(resp))
        if (Serial2.available()) resp[n++] = Serial2.read();

    Serial.printf("  rx=%2d tx=%2d M0=%d M1=%d baud=%6lu -> %2u byte(s)", rxPin, txPin,
                  m0, m1, (unsigned long)baud, (unsigned)n);
    for (size_t i = 0; i < n; i++) Serial.printf(" %02X", resp[i]);
    bool ok = n >= 11 && resp[0] == 0xC1 && resp[1] == 0x00 && resp[2] == 0x08;
    Serial.println(ok ? "   <== OK" : "");
    return ok;
}

void setup() {
    Serial.begin(115200);
    delay(800);
    Serial.println(F("\n===== E220 diagnostic ====="));
    Serial.printf("Pins: E220 TXD->GPIO%d, RXD<-GPIO%d, M0=%d, M1=%d, AUX=%d\n",
                  PIN_E220_TXD, PIN_E220_RXD, PIN_E220_M0, PIN_E220_M1, PIN_E220_AUX);

    auxReport();

    Serial.println(F("--- read-config attempts ---"));
    struct { int rx, tx; uint8_t m0, m1; const char *label; } combos[] = {
        {PIN_E220_TXD, PIN_E220_RXD, PIN_E220_M0, PIN_E220_M1, "as configured"},
        {PIN_E220_RXD, PIN_E220_TXD, PIN_E220_M0, PIN_E220_M1, "RX/TX swapped"},
        {PIN_E220_TXD, PIN_E220_RXD, PIN_E220_M1, PIN_E220_M0, "M0/M1 swapped"},
        {PIN_E220_RXD, PIN_E220_TXD, PIN_E220_M1, PIN_E220_M0, "both swapped"},
    };
    bool found = false;
    for (auto &c : combos) {
        Serial.printf("[%s]\n", c.label);
        for (uint32_t b : kBauds) {
            if (tryRead(c.rx, c.tx, c.m0, c.m1, b)) { found = true; break; }
        }
        if (found) { Serial.printf("==> Module answers with: %s\n", c.label); break; }
    }
    if (!found)
        Serial.println(F("==> No answer in any combination: module power/GND, a dead module,\n"
                         "    or the wires do not go to the pins listed above."));

    setPins(PIN_E220_M0, PIN_E220_M1, false, false);   // back to normal mode
    Serial.println(F("===== done (press EN to run again) ====="));
}

void loop() {}

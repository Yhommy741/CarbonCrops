#pragma once
// Minimal Arduino.h for running firmware unit tests on the PC (pio test -e native).
// Only what Filter.cpp and Battery.cpp use. The ADC returns fakeAdcMv, which a
// test sets to simulate a battery voltage.
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define INPUT    0x01
#define ADC_11db 3

inline uint32_t fakeAdcMv = 0;   // millivolts at the ADC pin

inline void     pinMode(uint8_t, uint8_t) {}
inline void     analogReadResolution(uint8_t) {}
inline void     analogSetPinAttenuation(uint8_t, int) {}
inline void     delayMicroseconds(uint32_t) {}
inline uint32_t analogReadMilliVolts(uint8_t) { return fakeAdcMv; }

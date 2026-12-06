#pragma once
// =============================================================================
//  Battery.h — 1S LiFePO4 battery: voltage and state of charge (SoC)
//
//  Voltage is read through a resistor divider on PIN_BATTERY_ADC:
//
//      BAT+ ──[ R_TOP 100.4k ]──┬──[ R_BOTTOM 56.7k ]── GND
//                               ├── ADC pin (GPIO36 / VP)
//                               └──[ 100 nF ]──── GND   (steadies the reading)
//
//      V_battery = V_adc * (R_TOP + R_BOTTOM) / R_BOTTOM
//
//  SoC comes from the cell's open-circuit voltage (OCV) through the lookup
//  table below, with linear interpolation between its 5 % steps.
//
//  ACCURACY: LiFePO4 has a very flat curve. Between ~30 % and ~90 % the
//  voltage only moves ~130 mV (about 2 mV per 1 %), so a 10 mV reading error
//  is already ~5 % SoC. For a good reading:
//    - read at rest: radio and sensor off, ideally >= a few minutes after
//      charging or a heavy load (charging/load shift the voltage by 10-50 mV)
//    - calibrate the ADC with a multimeter (BATTERY_CAL_SCALE / OFFSET)
//    - trust the low end (< 20 %) and the "full" end most; the middle is a
//      rough estimate. A coulomb counter (e.g. INA219) is needed for better.
// =============================================================================
#include <Arduino.h>

// ---- Voltage divider ----------------------------------------------------------
// Measured values. Ratio 2.77: 3.65 V (full) -> 1.32 V, 2.50 V (empty) -> 0.90 V,
// inside the ESP32 ADC's most linear range (~0.15-2.45 V at 11 dB).
// Drain through the divider: ~23 uA (~0.6 mAh/day).
#define BATTERY_R_TOP_OHM     100400.0f
#define BATTERY_R_BOTTOM_OHM  56700.0f
#define BATTERY_DIVIDER_RATIO \
    ((BATTERY_R_TOP_OHM + BATTERY_R_BOTTOM_OHM) / BATTERY_R_BOTTOM_OHM)

// ---- ADC reading ----------------------------------------------------------------
// Readings per measurement (<= FILTER_MAX_VALUES), combined with a trimmed mean
// that drops the BATTERY_ADC_TRIM lowest and highest (noise spikes)
#define BATTERY_ADC_SAMPLES      32
#define BATTERY_ADC_TRIM         4
#define BATTERY_ADC_INTERVAL_US  200   // between readings

// Correction after the divider ratio: V = V_measured * SCALE + OFFSET.
// Calibrate with a multimeter at two battery voltages (e.g. 3.0 V and 3.4 V):
//   scale  = (true2 - true1) / (read2 - read1)
//   offset = true1 - read1 * scale
#define BATTERY_CAL_SCALE     1.0f
#define BATTERY_CAL_OFFSET_V  0.0f

// ---- LiFePO4 cell (1S, 3.2 V nominal, 30000 mAh) -----------------------------------
// Capacity is for reference / runtime estimates only: SoC comes from the voltage.
#define BATTERY_CAPACITY_MAH  30000UL
#define BATTERY_CHARGE_V    3.65f   // charger end voltage (reads high while charging)
#define BATTERY_LOW_V       3.044f  // 20 %: report low battery
#define BATTERY_CRITICAL_V  2.889f  // 10 %: skip LoRa TX, sleep longer
#define BATTERY_EMPTY_V     2.733f  // 5 %: stop, protect the cell (BMS cut-off ~2.5 V)

// ---- OCV -> SoC lookup table (rested cell, ~25 °C) --------------------------------
// Project scale: 3.20 V = 100 % (our full battery), 2.50 V = 0 % (BMS cut-off).
// The typical LiFePO4 curve shape (3.40 V full) squeezed into 2.50-3.20 V:
//   v = 2500 + (v_typical - 2500) * 700 / 900   [mV]
// Every 5 %. Sorted high -> low voltage.
// Values in mV so the table is exact; replace with your cell's datasheet curve
// if you have it. Above the first row = 100 %, below the last = 0 %.
// (A table can't be a #define, so this one stays a constexpr array.)
struct BatteryOcvPoint {
    uint16_t mv;
    uint8_t  percent;
};

constexpr BatteryOcvPoint BATTERY_OCV_TABLE[] = {
    {3200,  100},
    {3181,   95},
    {3161,   90},
    {3149,   85},
    {3138,   80},
    {3130,   75},
    {3122,   70},
    {3111,   65},
    {3099,   60},
    {3095,   55},
    {3091,   50},
    {3087,   45},
    {3083,   40},
    {3072,   35},
    {3060,   30},
    {3052,   25},
    {3044,   20},
    {3006,   15},
    {2889,   10},
    {2733,    5},
    {2500,    0},
};

#define BATTERY_OCV_TABLE_LEN \
    (sizeof(BATTERY_OCV_TABLE) / sizeof(BATTERY_OCV_TABLE[0]))

// ---- API --------------------------------------------------------------------------
enum class BatteryStatus : uint8_t {
    Ok,         // above BATTERY_LOW_V
    Low,        // <= BATTERY_LOW_V
    Critical,   // <= BATTERY_CRITICAL_V
    Empty,      // <= BATTERY_EMPTY_V
};

struct BatteryResult {
    float         voltage;   // battery voltage [V] after divider + calibration, NAN if failed
    float         percent;   // 0.0-100.0 % from BATTERY_OCV_TABLE
    BatteryStatus status;
};

// Configure the ADC pin (12 bit, 11 dB attenuation). Call once in setup().
void batteryBegin();

// Battery voltage [V]: BATTERY_ADC_SAMPLES calibrated readings (eFuse),
// trimmed mean, divider ratio and BATTERY_CAL_*.
float batteryReadVoltage();

// 0.0-100.0 % from a rested-cell voltage, interpolated in BATTERY_OCV_TABLE.
float batteryVoltageToPercent(float voltage);

// Read voltage, percent and status in one call. Read while the radio is idle.
BatteryResult batteryRead();

const char *batteryStatusName(BatteryStatus status);

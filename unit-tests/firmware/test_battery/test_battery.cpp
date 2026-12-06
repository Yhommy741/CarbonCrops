// Battery (src/Battery.cpp): ADC -> voltage (divider 100.4k / 56.7k) -> LiFePO4 %.
// The ADC is faked (stubs/Arduino.h: fakeAdcMv), so no hardware is needed.
#include <unity.h>

#include "Battery.h"

void setUp() {}
void tearDown() {}

// ---- voltage -> percent (BATTERY_OCV_TABLE) ------------------------------------
void test_table_points() {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, batteryVoltageToPercent(3.200f));   // our full battery
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f,  batteryVoltageToPercent(3.091f));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 30.0f,  batteryVoltageToPercent(3.060f));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 20.0f,  batteryVoltageToPercent(3.044f));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f,   batteryVoltageToPercent(2.500f));
}

void test_interpolates_between_points() {
    // halfway between 3.052 V (25 %) and 3.060 V (30 %)
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 27.5f, batteryVoltageToPercent(3.056f));
}

void test_clamped_outside_table() {
    TEST_ASSERT_EQUAL_FLOAT(100.0f, batteryVoltageToPercent(3.65f));   // charging
    TEST_ASSERT_EQUAL_FLOAT(100.0f, batteryVoltageToPercent(3.30f));   // above full (3.3 V supply)
    TEST_ASSERT_EQUAL_FLOAT(0.0f,   batteryVoltageToPercent(2.0f));
}

void test_never_decreases_with_voltage() {
    float prev = -1.0f;
    for (int mv = 2400; mv <= 3700; mv++) {
        float pct = batteryVoltageToPercent(mv / 1000.0f);
        TEST_ASSERT_TRUE(pct >= 0.0f && pct <= 100.0f);
        TEST_ASSERT_TRUE_MESSAGE(pct >= prev - 1e-3f, "percent went down as voltage went up");
        prev = pct;
    }
}

void test_failed_read_is_nan() {
    TEST_ASSERT_TRUE(isnan(batteryVoltageToPercent(NAN)));
}

// ---- ADC -> voltage (divider) ------------------------------------------------------
void test_divider_ratio() {
    // (100.4k + 56.7k) / 56.7k = 2.7707
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 2.7707f, BATTERY_DIVIDER_RATIO);
}

void test_adc_to_battery_voltage() {
    fakeAdcMv = 1200;   // 1.200 V at the pin
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.200f * 2.7707f, batteryReadVoltage());
}

void test_full_and_empty_cell_stay_in_adc_range() {
    // 3.65 V and 2.50 V at the battery must be readable at 11 dB (~0.15-2.45 V)
    float full  = 3.65f / BATTERY_DIVIDER_RATIO;
    float empty = 2.50f / BATTERY_DIVIDER_RATIO;
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.32f, full);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.90f, empty);
}

// ---- status ----------------------------------------------------------------------
static BatteryStatus statusAt(float batteryV) {
    fakeAdcMv = (uint32_t)lroundf(batteryV / BATTERY_DIVIDER_RATIO * 1000.0f);
    return batteryRead().status;
}

void test_status_levels() {
    TEST_ASSERT_EQUAL(BatteryStatus::Ok,       statusAt(3.20f));
    TEST_ASSERT_EQUAL(BatteryStatus::Low,      statusAt(3.00f));
    TEST_ASSERT_EQUAL(BatteryStatus::Critical, statusAt(2.80f));
    TEST_ASSERT_EQUAL(BatteryStatus::Empty,    statusAt(2.60f));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_table_points);
    RUN_TEST(test_interpolates_between_points);
    RUN_TEST(test_clamped_outside_table);
    RUN_TEST(test_never_decreases_with_voltage);
    RUN_TEST(test_failed_read_is_nan);
    RUN_TEST(test_divider_ratio);
    RUN_TEST(test_adc_to_battery_voltage);
    RUN_TEST(test_full_and_empty_cell_stay_in_adc_range);
    RUN_TEST(test_status_levels);
    return UNITY_END();
}

// Filter (src/Filter.cpp): turns 10 ultrasonic readings into one water level.
// The node uses FilterType::Mean (AppConfig.h).
#include <unity.h>

#include "Filter.h"

void setUp() {}
void tearDown() {}

void test_mean() {
    float v[] = {10, 20, 30, 40};
    FilterResult r = filterApply(v, 4, FilterType::Mean);
    TEST_ASSERT_TRUE(r.ok);
    TEST_ASSERT_EQUAL(4, r.validCount);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 25.0f, r.value);
}

void test_mean_skips_missing_echoes() {
    float v[] = {10, NAN, 20, NAN, 30};
    FilterResult r = filterApply(v, 5, FilterType::Mean);
    TEST_ASSERT_TRUE(r.ok);
    TEST_ASSERT_EQUAL(3, r.validCount);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 20.0f, r.value);
}

void test_too_few_valid_readings_is_no_reading() {
    // AppConfig: APP_ULTRASONIC_MIN_VALID = 5 of 10
    float v[10] = {10, 11, 12, 13, NAN, NAN, NAN, NAN, NAN, NAN};
    FilterResult r = filterApply(v, 10, FilterType::Mean, 5);
    TEST_ASSERT_FALSE(r.ok);
    TEST_ASSERT_TRUE(isnan(r.value));
}

void test_all_missing() {
    float v[] = {NAN, NAN, NAN};
    FilterResult r = filterApply(v, 3, FilterType::Mean);
    TEST_ASSERT_FALSE(r.ok);
    TEST_ASSERT_EQUAL(0, r.validCount);
}

void test_median_odd_and_even() {
    float odd[]  = {5, 1, 100, 3, 4};   // sorted 1 3 4 5 100
    float even[] = {4, 1, 3, 2};        // sorted 1 2 3 4
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 4.0f, filterApply(odd, 5, FilterType::Median).value);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 2.5f, filterApply(even, 4, FilterType::Median).value);
}

void test_trimmed_mean_drops_spikes() {
    float v[] = {0, 10, 10, 10, 10, 500};   // one spike at each end
    FilterResult r = filterApply(v, 6, FilterType::TrimmedMean, 1, 1);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 10.0f, r.value);
}

void test_input_not_modified() {
    float v[] = {3, 1, 2};
    filterApply(v, 3, FilterType::Median);
    TEST_ASSERT_EQUAL_FLOAT(3, v[0]);
    TEST_ASSERT_EQUAL_FLOAT(1, v[1]);
    TEST_ASSERT_EQUAL_FLOAT(2, v[2]);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_mean);
    RUN_TEST(test_mean_skips_missing_echoes);
    RUN_TEST(test_too_few_valid_readings_is_no_reading);
    RUN_TEST(test_all_missing);
    RUN_TEST(test_median_odd_and_even);
    RUN_TEST(test_trimmed_mean_drops_spikes);
    RUN_TEST(test_input_not_modified);
    return UNITY_END();
}

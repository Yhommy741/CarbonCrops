// LoRa packet (firmware/CarbonCrop Sensor Node/include/CarbonCropPacket.h): size, CRC, validity checks.
// The gateway accepts a packet only if isValid() passes, so these guard Pipeline 01
// at the radio end: a corrupted packet must never be stored.
#include <unity.h>

#include "CarbonCropPacket.h"

using namespace ccp;

void setUp() {}
void tearDown() {}

static WaterLevelPacket makePacket() {
    WaterLevelPacket p;
    memset(&p, 0, sizeof(p));
    p.nodeId     = 1;
    p.seq        = 42;
    p.latE6      = 13736717;
    p.lonE6      = 100523186;
    p.batteryPct = 87;
    p.count      = MAX_SAMPLES;
    for (uint8_t i = 0; i < MAX_SAMPLES; i++) {
        p.samples[i].unixTime     = 1795410000u + i * 600u;
        p.samples[i].waterLevelMm = (int16_t)(-61 - i);
    }
    finalize(p);
    return p;
}

void test_packet_is_56_bytes() {
    // 18 header (ID, seq, GPS, battery, count) + 6 x 6 samples + 2 CRC
    TEST_ASSERT_EQUAL(56, sizeof(WaterLevelPacket));
}

void test_crc16_ccitt_check_value() {
    // Standard check value of CRC-16/CCITT-FALSE for "123456789"
    const char *s = "123456789";
    TEST_ASSERT_EQUAL_HEX16(0x29B1, crc16((const uint8_t *)s, 9));
}

void test_finalized_packet_is_valid() {
    WaterLevelPacket p = makePacket();
    TEST_ASSERT_TRUE(isValid(p));
    TEST_ASSERT_EQUAL('C', p.magic[0]);
    TEST_ASSERT_EQUAL(VERSION, p.version);
}

void test_any_changed_byte_is_rejected() {
    const WaterLevelPacket good = makePacket();
    for (size_t i = 0; i < sizeof(good); i++) {
        WaterLevelPacket p = good;
        reinterpret_cast<uint8_t *>(&p)[i] ^= 0x01;   // one bit flipped in the air
        TEST_ASSERT_FALSE_MESSAGE(isValid(p), "a corrupted byte was accepted");
    }
}

void test_battery_range() {
    WaterLevelPacket p = makePacket();
    p.batteryPct = 100;             finalize(p); TEST_ASSERT_TRUE(isValid(p));
    p.batteryPct = 0;               finalize(p); TEST_ASSERT_TRUE(isValid(p));
    p.batteryPct = BATTERY_UNKNOWN; finalize(p); TEST_ASSERT_TRUE(isValid(p));
    p.batteryPct = 101;             finalize(p); TEST_ASSERT_FALSE(isValid(p));
}

void test_too_many_samples_rejected() {
    WaterLevelPacket p = makePacket();
    p.count = MAX_SAMPLES + 1;
    finalize(p);
    TEST_ASSERT_FALSE(isValid(p));
}

void test_other_version_rejected() {
    WaterLevelPacket p = makePacket();
    p.version = VERSION - 1;   // old firmware
    p.crc = crc16(reinterpret_cast<const uint8_t *>(&p), offsetof(WaterLevelPacket, crc));
    TEST_ASSERT_FALSE(isValid(p));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_packet_is_56_bytes);
    RUN_TEST(test_crc16_ccitt_check_value);
    RUN_TEST(test_finalized_packet_is_valid);
    RUN_TEST(test_any_changed_byte_is_rejected);
    RUN_TEST(test_battery_range);
    RUN_TEST(test_too_many_samples_rejected);
    RUN_TEST(test_other_version_rejected);
    return UNITY_END();
}

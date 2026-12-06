#include "Rtc.h"

#include <Wire.h>
#include <esp_system.h>
#include <sys/time.h>

#include "NodeConfig.h"
#include "PinConfig.h"

// rtcSyncFromGps() only rewrites the clock when it is off by more than this [s]
#define RTC_SYNC_TOLERANCE_S  2

static constexpr uint8_t DS3231_ADDR   = 0x68;
static constexpr uint8_t DS3231_TIME   = 0x00;   // 0x00..0x06 seconds..year
static constexpr uint8_t DS3231_ALARM1 = 0x07;   // 0x07..0x0A sec, min, hour, date
static constexpr uint8_t DS3231_CTRL   = 0x0E;   // bit 2 INTCN, bit 1 A2IE, bit 0 A1IE
static constexpr uint8_t DS3231_STATUS = 0x0F;   // bit 7 OSF (time lost), bit 1 A2F, bit 0 A1F

static bool s_valid = false;

// Days since 1970-01-01 for a civil date (Howard Hinnant's algorithm)
static int32_t daysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int32_t)doe - 719468;
}

time_t rtcMakeUtc(int year, int month, int day, int hh, int mm, int ss) {
    return (time_t)daysFromCivil(year, (unsigned)month, (unsigned)day) * 86400 +
           hh * 3600 + mm * 60 + ss;
}

static void setSystemClock(time_t utc) {
    timeval tv = {utc, 0};
    settimeofday(&tv, nullptr);
}

// ---- DS3231 -------------------------------------------------------------------
static uint8_t bcd2bin(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
static uint8_t bin2bcd(uint8_t v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }

static bool dsReadRegs(uint8_t reg, uint8_t *buf, uint8_t n) {
    Wire.beginTransmission(DS3231_ADDR);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(DS3231_ADDR, n) != n) return false;
    for (uint8_t i = 0; i < n; i++) buf[i] = (uint8_t)Wire.read();
    return true;
}

static bool dsWriteRegs(uint8_t reg, const uint8_t *buf, uint8_t n) {
    Wire.beginTransmission(DS3231_ADDR);
    Wire.write(reg);
    Wire.write(buf, n);
    return Wire.endTransmission() == 0;
}

// false = no DS3231 on the bus, or it has lost its time (OSF set)
static bool dsReadTime(time_t &utc) {
    uint8_t st;
    if (!dsReadRegs(DS3231_STATUS, &st, 1)) return false;
    if (st & 0x80) return false;

    uint8_t r[7];
    if (!dsReadRegs(DS3231_TIME, r, 7)) return false;
    int ss = bcd2bin(r[0] & 0x7F);
    int mm = bcd2bin(r[1] & 0x7F);
    int hh;
    if (r[2] & 0x40) {                                // 12 h mode (set by another tool)
        hh = bcd2bin(r[2] & 0x1F) % 12 + ((r[2] & 0x20) ? 12 : 0);
    } else {
        hh = bcd2bin(r[2] & 0x3F);
    }
    int dd = bcd2bin(r[4] & 0x3F);
    int mo = bcd2bin(r[5] & 0x1F);
    int yy = 2000 + bcd2bin(r[6]);
    if (mo < 1 || mo > 12 || dd < 1 || dd > 31 || hh > 23 || mm > 59 || ss > 59)
        return false;
    utc = rtcMakeUtc(yy, mo, dd, hh, mm, ss);
    return true;
}

static bool dsWriteTime(time_t utc) {
    tm t;
    gmtime_r(&utc, &t);
    uint8_t r[7] = {
        bin2bcd((uint8_t)t.tm_sec),
        bin2bcd((uint8_t)t.tm_min),
        bin2bcd((uint8_t)t.tm_hour),                  // bit 6 = 0: 24 h mode
        (uint8_t)(t.tm_wday + 1),                     // 1..7
        bin2bcd((uint8_t)t.tm_mday),
        bin2bcd((uint8_t)(t.tm_mon + 1)),             // century bit 0 = 20xx
        bin2bcd((uint8_t)(t.tm_year - 100)),
    };
    if (!dsWriteRegs(DS3231_TIME, r, 7)) return false;

    uint8_t st;                                       // clear OSF: time is valid now
    if (!dsReadRegs(DS3231_STATUS, &st, 1)) return false;
    st &= (uint8_t)~0x80;
    return dsWriteRegs(DS3231_STATUS, &st, 1);
}

// Clear A1F/A2F, keep OSF and the other bits as they are
static bool dsClearAlarmFlags() {
    uint8_t st;
    if (!dsReadRegs(DS3231_STATUS, &st, 1)) return false;
    if (!(st & 0x03)) return true;
    st &= (uint8_t)~0x03;
    return dsWriteRegs(DS3231_STATUS, &st, 1);
}

// ---- Fallback: firmware build time (local time) -------------------------------
static time_t buildTimeUtc() {
    static const char kMonths[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char mon[4] = {0};
    int day, year, hh, mm, ss;
    sscanf(__DATE__, "%3s %d %d", mon, &day, &year);
    sscanf(__TIME__, "%d:%d:%d", &hh, &mm, &ss);
    int month = (int)((strstr(kMonths, mon) - kMonths) / 3 + 1);
    return rtcMakeUtc(year, month, day, hh, mm, ss) - LOCAL_UTC_OFFSET_S;
}

// ---- API ----------------------------------------------------------------------
void rtcBegin() {
    Wire.begin(PIN_RTC_SDA, PIN_RTC_SCL);
    dsClearAlarmFlags();   // release INT/SQW (it woke us, or is left from before)

#if RTC_SET_FROM_BUILD_TIME
    if (esp_reset_reason() != ESP_RST_DEEPSLEEP) {
        time_t build = buildTimeUtc();
        bool ok = dsWriteTime(build);
        char ts[24];
        rtcFormatLocal(build, ts, sizeof(ts));
        Serial.printf("[RTC] set to build time %s%s (RTC_SET_FROM_BUILD_TIME)\n", ts,
                      ok ? "" : " - DS3231 write FAILED");
    }
#endif

    time_t utc;
    if (dsReadTime(utc)) {
        setSystemClock(utc);
        s_valid = true;
        return;
    }

    s_valid = false;
    // No DS3231 time. The ESP32 clock keeps running through deep sleep, so only
    // fall back to the build time on a real power-on/reset.
    if (esp_reset_reason() != ESP_RST_DEEPSLEEP) {
        setSystemClock(buildTimeUtc());
        Serial.println(F("[RTC] DS3231 missing or time lost - using build time until GPS fix"));
    }
}

time_t rtcNow() {
    return time(nullptr);
}

bool rtcIsValid() {
    return s_valid;
}

void rtcSyncFromGps(time_t utc) {
    if (utc < rtcMakeUtc(2024, 1, 1, 0, 0, 0)) return;   // not a real GPS time
    time_t now  = rtcNow();
    time_t diff = utc > now ? utc - now : now - utc;
    if (s_valid && diff <= RTC_SYNC_TOLERANCE_S) return;

    setSystemClock(utc);
    bool ok = dsWriteTime(utc);
    s_valid = true;
    Serial.printf("[RTC] set from GPS (was %ld s off)%s\n", (long)diff,
                  ok ? "" : " - DS3231 write FAILED");
}

bool rtcSetAlarm(time_t utc) {
    tm t;
    gmtime_r(&utc, &t);
    // A1M1..A1M4 (bit 7) = 0 and DY/DT = 0: match seconds, minutes, hours, date
    uint8_t a[4] = {
        bin2bcd((uint8_t)t.tm_sec),
        bin2bcd((uint8_t)t.tm_min),
        bin2bcd((uint8_t)t.tm_hour),
        bin2bcd((uint8_t)t.tm_mday),
    };
    if (!dsWriteRegs(DS3231_ALARM1, a, 4)) return false;

    uint8_t ctrl;                                     // INT/SQW = alarm output, Alarm 1 only
    if (!dsReadRegs(DS3231_CTRL, &ctrl, 1)) return false;
    ctrl = (uint8_t)((ctrl | 0x04 | 0x01) & ~0x02);
    if (!dsWriteRegs(DS3231_CTRL, &ctrl, 1)) return false;

    return dsClearAlarmFlags();
}

void rtcClearAlarm() {
    dsClearAlarmFlags();
}

void rtcFormatLocal(time_t utc, char *buf, size_t len) {
    time_t local = utc + LOCAL_UTC_OFFSET_S;
    tm t;
    gmtime_r(&local, &t);
    strftime(buf, len, "%Y-%m-%d %H:%M:%S", &t);
}

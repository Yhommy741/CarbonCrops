#include "Gps.h"

#include <stdlib.h>
#include <string.h>

#include "PinConfig.h"
#include "Rtc.h"

// ---- NMEA line buffer + last fix ---------------------------------------------
static char     s_line[100];
static size_t   s_len      = 0;
static bool     s_haveFix  = false;
static GpsFix   s_fix      = {};
static uint32_t s_fixMs    = 0;      // millis() when s_fix was parsed

static int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

// "$....*hh": XOR of everything between '$' and '*' must equal hh
static bool checksumOk(const char *s) {
    if (s[0] != '$') return false;
    uint8_t sum = 0;
    const char *p = s + 1;
    while (*p && *p != '*') sum ^= (uint8_t)*p++;
    if (*p != '*') return false;
    int hi = hexVal(p[1]), lo = hexVal(p[2]);
    return hi >= 0 && lo >= 0 && sum == (uint8_t)((hi << 4) | lo);
}

// NMEA "ddmm.mmmm" / "dddmm.mmmm" -> decimal degrees
static double nmeaToDeg(const char *v, char hemi) {
    double raw = atof(v);
    int    deg = (int)(raw / 100.0);
    double d   = deg + (raw - deg * 100.0) / 60.0;
    return (hemi == 'S' || hemi == 'W') ? -d : d;
}

// $xxRMC,hhmmss.ss,A,llll.ll,N,yyyyy.yy,E,spd,cog,ddmmyy,...*hh
static void parseRmc(char *s) {
    char *f[13] = {0};
    int   n     = 0;
    char *star  = strchr(s, '*');
    if (star) *star = '\0';
    // Split on ',' keeping empty fields (strtok would skip them)
    for (char *p = s; n < 13; ) {
        f[n++] = p;
        char *c = strchr(p, ',');
        if (!c) break;
        *c = '\0';
        p = c + 1;
    }
    if (n < 10) return;
    if (f[2][0] != 'A') return;                       // A = valid, V = no fix
    if (strlen(f[1]) < 6 || strlen(f[9]) != 6) return;
    if (!f[3][0] || !f[4][0] || !f[5][0] || !f[6][0]) return;

    auto two = [](const char *p) { return (p[0] - '0') * 10 + (p[1] - '0'); };
    int hh = two(f[1]), mm = two(f[1] + 2), ss = two(f[1] + 4);
    int dd = two(f[9]), mo = two(f[9] + 2), yy = two(f[9] + 4);
    if (mo < 1 || mo > 12 || dd < 1 || dd > 31 || hh > 23 || mm > 59 || ss > 60) return;

    s_fix.latitude  = nmeaToDeg(f[3], f[4][0]);
    s_fix.longitude = nmeaToDeg(f[5], f[6][0]);
    s_fix.utc       = rtcMakeUtc(2000 + yy, mo, dd, hh, mm, ss);
    s_fix.valid     = true;
    s_fixMs         = millis();
    s_haveFix       = true;
}

static void handleLine(char *s) {
    if (!checksumOk(s)) return;
    // Talker ID can be GP, GN, GL, GA, BD ... -> only check the sentence type
    if (strlen(s) > 6 && strncmp(s + 3, "RMC,", 4) == 0) parseRmc(s);
}

void gpsBegin() {
    s_len     = 0;
    s_haveFix = false;
    s_fix     = {};
    Serial1.begin(GPS_BAUD, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);
}

bool gpsRead(GpsFix &fix) {
    while (Serial1.available()) {
        char c = (char)Serial1.read();
        if (c == '$') s_len = 0;                      // start of a sentence
        if (c == '\r' || c == '\n') {
            if (s_len) {
                s_line[s_len] = '\0';
                handleLine(s_line);
                s_len = 0;
            }
        } else if (s_len < sizeof(s_line) - 1) {
            s_line[s_len++] = c;
        } else {
            s_len = 0;                                // too long: drop it
        }
    }

    fix = s_fix;
    if (s_haveFix) fix.utc += (millis() - s_fixMs) / 1000;   // age of the fix
    return fix.valid;
}

void gpsEnd() {
    Serial1.end();
    pinMode(PIN_GPS_RX, INPUT);
    pinMode(PIN_GPS_TX, INPUT);
}

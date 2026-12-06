#pragma once
// =============================================================================
//  Gps.h — position of the node (sent once per packet) and GPS time
//
//  Any NMEA-0183 GPS module on Serial1 (u-blox NEO-6M / NEO-M8N, ATGM336H,
//  L80, ...). Only the RMC sentence ($GPRMC / $GNRMC / ...) is used: it holds
//  position, UTC time and date. Baud rate: GPS_BAUD in PinConfig.h.
// =============================================================================
#include <Arduino.h>
#include <time.h>

struct GpsFix {
    double latitude;    // degrees, + north
    double longitude;   // degrees, + east
    bool   valid;       // false = no fix (the packet then carries 0, 0)
    time_t utc;         // GPS time, seconds since 1970-01-01 UTC (only if valid)
};

// Start the GPS UART (Serial1). The module must be powered (powerGps(true)).
void gpsBegin();

// Stop the UART and float the GPS pins before its power is cut.
void gpsEnd();

// Read all waiting NMEA data. Fills fix with the latest valid RMC fix since
// gpsBegin(). Returns fix.valid. Call it often (it does not block).
bool gpsRead(GpsFix &fix);

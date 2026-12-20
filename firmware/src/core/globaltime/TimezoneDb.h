#ifndef TIMEZONE_DB_H
#define TIMEZONE_DB_H

#include <time.h>

class TimezoneDb {
public:
    // Look up a POSIX TZ rule string (stored in flash) for an IANA timezone name
    // (e.g., "America/Denver" -> "MST7MDT,M3.2.0,M11.1.0"). Returns nullptr if not found.
    static const char *lookupPosixTz(const char *ianaName);

    // Compute the exact UTC offset in seconds (including DST) at the given UTC epoch
    // using ESP32 newlib's POSIX TZ evaluator. Returns true on success.
    static bool computeOffsetSeconds(const char *posixTz, time_t utcEpoch, int &offsetSeconds);
};

#endif // TIMEZONE_DB_H

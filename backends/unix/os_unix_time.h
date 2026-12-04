/**************************************************************************/
/*  os_unix_time.h                                                        */

#pragma once

#ifdef UNIX_ENABLED

#include "core/os/os.h"

#include <ctime>

// Counts microseconds from the moment start() runs, on the best monotonic
// clock the platform has.
class UnixClock final {
	uint64_t start_usec = 0;
#if defined(__APPLE__)
	double usec_per_tick = 0;
#endif

	uint64_t now_usec() const;

public:
	void start();
	uint64_t elapsed_usec() const;
};

OS::DateTime unix_datetime(const tm &in_time);
OS::TimeZoneInfo unix_time_zone(const tm &in_local_time);

// Reads an offset written as "+hhmm" or "-hhmm", as strftime gives for %z.
int unix_offset_minutes(const char *in_offset_text);

double unix_epoch_seconds();
void unix_sleep_usec(uint32_t in_usec);

#endif // UNIX_ENABLED

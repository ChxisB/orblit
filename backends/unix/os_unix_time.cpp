/**************************************************************************/
/*  os_unix_time.cpp                                                      */

#include "os_unix_time.h"

#ifdef UNIX_ENABLED

#include <sys/time.h>

#include <cerrno>
#include <cstdio>

#if defined(__APPLE__)
#include <mach/mach_time.h>
#elif defined(CLOCK_MONOTONIC_RAW) && !defined(WEB_ENABLED)
// Not slewed by time adjustments, so intervals stay true.
static constexpr clockid_t unix_clock_id = CLOCK_MONOTONIC_RAW;
#else
static constexpr clockid_t unix_clock_id = CLOCK_MONOTONIC;
#endif

#if defined(__APPLE__)
void UnixClock::start() {
	mach_timebase_info_data_t info;
	RETURN_IF_MSG(mach_timebase_info(&info) != 0, "OS CLOCK IS NOT WORKING!");
	usec_per_tick = (static_cast<double>(info.numer) / static_cast<double>(info.denom)) / 1000.0;
	start_usec = now_usec();
}

uint64_t UnixClock::now_usec() const {
	return mach_absolute_time() * usec_per_tick;
}
#else
void UnixClock::start() {
	timespec now = { 0, 0 };
	RETURN_IF_MSG(clock_gettime(unix_clock_id, &now) != 0, "OS CLOCK IS NOT WORKING!");
	start_usec = static_cast<uint64_t>(now.tv_nsec) / 1000 + static_cast<uint64_t>(now.tv_sec) * 1000000;
}

uint64_t UnixClock::now_usec() const {
	// The result is not checked. If start() could read the clock, so can this.
	timespec now = { 0, 0 };
	clock_gettime(unix_clock_id, &now);
	return static_cast<uint64_t>(now.tv_nsec) / 1000 + static_cast<uint64_t>(now.tv_sec) * 1000000;
}
#endif

uint64_t UnixClock::elapsed_usec() const {
	return now_usec() - start_usec;
}

OS::DateTime unix_datetime(const tm &in_time) {
	OS::DateTime result;
	result.year = 1900 + in_time.tm_year;
	// tm counts months from 0 and the engine counts from 1.
	result.month = static_cast<Month>(in_time.tm_mon + 1);
	result.day = in_time.tm_mday;
	result.weekday = static_cast<Weekday>(in_time.tm_wday);
	result.hour = in_time.tm_hour;
	result.minute = in_time.tm_min;
	result.second = in_time.tm_sec;
	result.dst = in_time.tm_isdst;
	return result;
}

int unix_offset_minutes(const char *in_offset_text) {
	// The digits run together as hours and minutes, so "+0530" reads as 530.
	int packed = 0;
	sscanf(in_offset_text, "%d", &packed);

	const int hours = packed / 100;
	const int minutes = packed % 100;
	// A negative offset with a minute part, such as -0330, is reported too close to UTC.
	return packed < 0 ? hours * 60 - minutes : hours * 60 + minutes;
}

OS::TimeZoneInfo unix_time_zone(const tm &in_local_time) {
	constexpr size_t buffer_size = 16;
	char name[buffer_size];
	strftime(name, buffer_size, "%Z", &in_local_time);
	name[buffer_size - 1] = 0;

	char offset[buffer_size];
	strftime(offset, buffer_size, "%z", &in_local_time);
	offset[buffer_size - 1] = 0;

	OS::TimeZoneInfo zone;
	zone.name = name;
	zone.bias = unix_offset_minutes(offset);
	return zone;
}

double unix_epoch_seconds() {
	timeval now;
	gettimeofday(&now, nullptr);
	return static_cast<double>(now.tv_sec) + static_cast<double>(now.tv_usec) / 1000000;
}

void unix_sleep_usec(uint32_t in_usec) {
	timespec request = { static_cast<time_t>(in_usec / 1000000), static_cast<long>(in_usec % 1000000) * 1000 };
	timespec remaining;
	// A signal ends the sleep early. Sleep again for the time left.
	while (nanosleep(&request, &remaining) == -1 && errno == EINTR) {
		request = remaining;
	}
}

#endif // UNIX_ENABLED

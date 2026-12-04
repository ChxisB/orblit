/**************************************************************************/
/*  sky_calendar.h                                                        */

#pragma once

#include "core/typedefs.h"

// A date and a time of day on the Gregorian calendar, in the clock of the
// place the sky is for. A calendar is always a real date: every field is
// checked when the value is made and after each change. The revision grows
// each time the value changes, so a reader can tell whether it has moved.
class SkyCalendar final {
public:
	static constexpr int MIN_YEAR = 1;
	static constexpr int MAX_YEAR = 9999;
	// The last hour a day can hold. A time of 24 or more is held to it. Only `advance` carries into the next day.
	static constexpr double MAX_HOURS = 24.0 - 1e-9;

private:
	int year = 2000;
	int month = 1;
	int day = 1;
	double hours = 0.0;
	uint32_t revision = 0;

	void store(int in_year, int in_month, int in_day, double in_hours);

public:
	SkyCalendar() = default;
	SkyCalendar(int in_year, int in_month, int in_day, double in_hours);

	[[nodiscard]] static bool is_leap_year(int in_year);
	[[nodiscard]] static int days_in_month(int in_year, int in_month);

	// Sets the whole value. A day past the end of its month becomes the last
	// day. An hour value that is not finite is ignored.
	void reset(int in_year, int in_month, int in_day, double in_hours);

	// Moves the clock by a number of hours, forwards or backwards. A value that
	// is not finite, or that would leave the year range, changes nothing.
	void advance(double in_hours);

	[[nodiscard]] int get_year() const { return year; }
	[[nodiscard]] int get_month() const { return month; }
	[[nodiscard]] int get_day() const { return day; }
	[[nodiscard]] double get_hours() const { return hours; }
	[[nodiscard]] uint32_t get_revision() const { return revision; }
};

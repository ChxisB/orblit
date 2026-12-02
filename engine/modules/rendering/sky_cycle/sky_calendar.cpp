/**************************************************************************/
/*  sky_calendar.cpp                                                      */

#include "sky_calendar.h"

#include "core/math/math_funcs.h"

namespace {

// Ten thousand years of days. A shift past this leaves the year range, and
// the bound keeps the conversion to an integer safe.
constexpr double MAX_DAY_SHIFT = 3700000.0;

struct Civil {
	int year;
	int month;
	int day;
};

// Both conversions count days from 1970-01-01. One count makes a roll across
// months, years and leap years a single step, with no loop.
int64_t days_from_civil(int p_year, int p_month, int p_day) {
	const int64_t shifted_year = p_month <= 2 ? p_year - 1 : p_year;
	const int64_t era = (shifted_year >= 0 ? shifted_year : shifted_year - 399) / 400;
	const int64_t year_of_era = shifted_year - era * 400;
	const int64_t march_month = p_month > 2 ? p_month - 3 : p_month + 9;
	const int64_t day_of_year = (153 * march_month + 2) / 5 + p_day - 1;
	const int64_t day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
	return era * 146097 + day_of_era - 719468;
}

Civil civil_from_days(int64_t p_days) {
	const int64_t shifted = p_days + 719468;
	const int64_t era = (shifted >= 0 ? shifted : shifted - 146096) / 146097;
	const int64_t day_of_era = shifted - era * 146097;
	const int64_t year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
	const int64_t day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
	const int64_t march_month = (5 * day_of_year + 2) / 153;
	const int month = int(march_month < 10 ? march_month + 3 : march_month - 9);
	const int year = int(year_of_era + era * 400 + (month <= 2 ? 1 : 0));
	return { year, month, int(day_of_year - (153 * march_month + 2) / 5 + 1) };
}

} // namespace

SkyCalendar::SkyCalendar(int p_year, int p_month, int p_day, double p_hours) {
	reset(p_year, p_month, p_day, p_hours);
	revision = 0;
}

bool SkyCalendar::is_leap_year(int p_year) {
	return (p_year % 4 == 0 && p_year % 100 != 0) || p_year % 400 == 0;
}

int SkyCalendar::days_in_month(int p_year, int p_month) {
	static constexpr int DAYS[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	const int month = CLAMP(p_month, 1, 12);
	return DAYS[month - 1] + (month == 2 && is_leap_year(p_year) ? 1 : 0);
}

void SkyCalendar::store(int p_year, int p_month, int p_day, double p_hours) {
	if (p_year == year && p_month == month && p_day == day && p_hours == hours) {
		return;
	}
	year = p_year;
	month = p_month;
	day = p_day;
	hours = p_hours;
	revision++;
}

void SkyCalendar::reset(int p_year, int p_month, int p_day, double p_hours) {
	const int new_year = CLAMP(p_year, MIN_YEAR, MAX_YEAR);
	const int new_month = CLAMP(p_month, 1, 12);
	const int new_day = CLAMP(p_day, 1, days_in_month(new_year, new_month));
	const double new_hours = Math::is_finite(p_hours) ? CLAMP(p_hours, 0.0, MAX_HOURS) : hours;
	store(new_year, new_month, new_day, new_hours);
}

void SkyCalendar::advance(double p_hours) {
	if (!Math::is_finite(p_hours)) {
		return;
	}
	const double total = hours + p_hours;
	const double whole_days = Math::floor(total / 24.0);
	if (Math::abs(whole_days) > MAX_DAY_SHIFT) {
		return;
	}
	const Civil date = civil_from_days(days_from_civil(year, month, day) + int64_t(whole_days));
	if (date.year < MIN_YEAR || date.year > MAX_YEAR) {
		return;
	}
	// A sum that rounds up to the next day lands a hair below zero. Zero is the right hour.
	store(date.year, date.month, date.day, CLAMP(total - whole_days * 24.0, 0.0, MAX_HOURS));
}

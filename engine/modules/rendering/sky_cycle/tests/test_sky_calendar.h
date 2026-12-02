/**************************************************************************/
/*  test_sky_calendar.h                                                   */

#pragma once

#include "../sky_calendar.h"

#include "tests/test_macros.h"

namespace TestSkyCalendar {

TEST_CASE("[Sky][SkyCalendar] The constructor clamps every field") {
	const SkyCalendar low(0, 0, 0, -5.0);
	CHECK(low.get_year() == 1);
	CHECK(low.get_month() == 1);
	CHECK(low.get_day() == 1);
	CHECK(low.get_hours() == doctest::Approx(0.0));

	const SkyCalendar high(20000, 13, 40, 30.0);
	CHECK(high.get_year() == 9999);
	CHECK(high.get_month() == 12);
	CHECK(high.get_day() == 31);
	CHECK(high.get_hours() < 24.0);
	CHECK(high.get_hours() > 23.99);
}

TEST_CASE("[Sky][SkyCalendar] A day past the end of a month clamps to its last day") {
	CHECK(SkyCalendar(2023, 4, 31, 0.0).get_day() == 30);
	CHECK(SkyCalendar(2023, 2, 31, 0.0).get_day() == 28);
	CHECK(SkyCalendar(2024, 2, 31, 0.0).get_day() == 29);
}

TEST_CASE("[Sky][SkyCalendar] Leap years follow the Gregorian rule") {
	CHECK(SkyCalendar::is_leap_year(2024));
	CHECK(SkyCalendar::is_leap_year(2000));
	CHECK_FALSE(SkyCalendar::is_leap_year(1900));
	CHECK_FALSE(SkyCalendar::is_leap_year(2023));
	CHECK(SkyCalendar::days_in_month(2024, 2) == 29);
	CHECK(SkyCalendar::days_in_month(1900, 2) == 28);
	CHECK(SkyCalendar::days_in_month(2023, 12) == 31);
}

TEST_CASE("[Sky][SkyCalendar] Advancing rolls the hour, day, month and year") {
	SkyCalendar calendar(2023, 12, 31, 23.0);
	calendar.advance(2.0);
	CHECK(calendar.get_year() == 2024);
	CHECK(calendar.get_month() == 1);
	CHECK(calendar.get_day() == 1);
	CHECK(calendar.get_hours() == doctest::Approx(1.0));

	calendar.advance(24.0 * 30.0);
	CHECK(calendar.get_month() == 1);
	CHECK(calendar.get_day() == 31);
	calendar.advance(24.0);
	CHECK(calendar.get_month() == 2);
	CHECK(calendar.get_day() == 1);
}

TEST_CASE("[Sky][SkyCalendar] The 29th of February exists in a leap year only") {
	SkyCalendar leap(2024, 2, 28, 12.0);
	leap.advance(24.0);
	CHECK(leap.get_month() == 2);
	CHECK(leap.get_day() == 29);
	leap.advance(24.0);
	CHECK(leap.get_month() == 3);
	CHECK(leap.get_day() == 1);

	SkyCalendar century(1900, 2, 28, 12.0);
	century.advance(24.0);
	CHECK(century.get_month() == 3);
	CHECK(century.get_day() == 1);
}

TEST_CASE("[Sky][SkyCalendar] Advancing backwards crosses a year") {
	SkyCalendar calendar(2024, 1, 1, 1.0);
	calendar.advance(-2.0);
	CHECK(calendar.get_year() == 2023);
	CHECK(calendar.get_month() == 12);
	CHECK(calendar.get_day() == 31);
	CHECK(calendar.get_hours() == doctest::Approx(23.0));

	calendar.advance(-24.0 * 365.0);
	CHECK(calendar.get_year() == 2022);
	CHECK(calendar.get_month() == 12);
	CHECK(calendar.get_day() == 31);
}

TEST_CASE("[Sky][SkyCalendar] A very long advance finishes and stays valid") {
	SkyCalendar calendar(2000, 1, 1, 0.0);
	calendar.advance(24.0 * 146097.0);
	CHECK(calendar.get_year() == 2400);
	CHECK(calendar.get_month() == 1);
	CHECK(calendar.get_day() == 1);
}

TEST_CASE("[Sky][SkyCalendar] An advance that leaves the year range or is not finite changes nothing") {
	SkyCalendar calendar(9999, 12, 31, 12.0);
	const uint32_t revision = calendar.get_revision();
	calendar.advance(24.0 * 2.0);
	calendar.advance(Math::INF);
	calendar.advance(Math::NaN);
	CHECK(calendar.get_year() == 9999);
	CHECK(calendar.get_day() == 31);
	CHECK(calendar.get_revision() == revision);
}

TEST_CASE("[Sky][SkyCalendar] The revision grows only when the value changes") {
	SkyCalendar calendar(2024, 6, 21, 12.0);
	const uint32_t start = calendar.get_revision();

	calendar.advance(0.0);
	CHECK(calendar.get_revision() == start);
	calendar.reset(2024, 6, 21, 12.0);
	CHECK(calendar.get_revision() == start);

	calendar.advance(0.5);
	CHECK(calendar.get_revision() == start + 1);
	calendar.reset(2024, 7, 1, 0.0);
	CHECK(calendar.get_revision() == start + 2);
}

} // namespace TestSkyCalendar

/**************************************************************************/
/*  test_sky_ephemeris.h                                                  */

#pragma once

#include "../sky_ephemeris.h"

#include "tests/test_macros.h"

namespace TestSkyEphemeris {

static double altitude(const Vector3 &in_direction) {
	return Math::rad_to_deg(Math::asin(in_direction.y));
}

static SkySolution solve_at(int in_year, int in_month, int in_day, double in_hours, double in_latitude, double in_longitude = 0.0) {
	return SkyEphemeris::solve(SkyEphemeris::day_number(in_year, in_month, in_day, in_hours), SkyPlace(in_latitude, in_longitude));
}

TEST_CASE("[Sky][SkyEphemeris] Day number matches the published epoch") {
	CHECK(SkyEphemeris::day_number(2000, 1, 1, 12.0) == doctest::Approx(1.5));
	CHECK(SkyEphemeris::day_number(1999, 12, 31, 0.0) == doctest::Approx(0.0));
	// JD 2460390.0 is 2024-03-20 12:00 UT.
	CHECK(SkyEphemeris::day_number(2024, 3, 20, 12.0) == doctest::Approx(8846.5));
}

TEST_CASE("[Sky][SkyPlace] Latitude clamps and longitude wraps") {
	CHECK(SkyPlace(95.0, 0.0).get_latitude() == doctest::Approx(90.0));
	CHECK(SkyPlace(-100.0, 0.0).get_latitude() == doctest::Approx(-90.0));
	CHECK(SkyPlace(0.0, 190.0).get_longitude() == doctest::Approx(-170.0));
	CHECK(SkyPlace(0.0, -190.0).get_longitude() == doctest::Approx(170.0));
	CHECK(SkyPlace(0.0, 180.0).get_longitude() == doctest::Approx(-180.0));
	CHECK(SkyPlace(51.5, -0.1).get_longitude() == doctest::Approx(-0.1));
}

TEST_CASE("[Sky][SkyEphemeris] Sidereal time at J2000 is the Greenwich value") {
	// 280.46061837 degrees is 18h 41m 50.5s. The equinox then lies this far
	// round from the local meridian.
	const SkySolution solution = SkyEphemeris::solve(1.5, SkyPlace(0.0, 0.0));
	const Vector3 equinox = solution.sky_rotation.xform(Vector3(1, 0, 0));
	const double sidereal = Math::deg_to_rad(280.46061837);
	CHECK(equinox.x == doctest::Approx(-Math::sin(sidereal)).epsilon(0.001));
	CHECK(equinox.y == doctest::Approx(Math::cos(sidereal)).epsilon(0.001));
	CHECK(equinox.z == doctest::Approx(0.0).epsilon(0.001));
}

TEST_CASE("[Sky][SkyEphemeris] The sun's declination follows the seasons") {
	// At the north pole the altitude is the declination.
	CHECK(altitude(solve_at(2024, 6, 20, 21.0, 90.0).sun) == doctest::Approx(23.44).epsilon(0.005));
	CHECK(altitude(solve_at(2024, 3, 20, 3.1, 90.0).sun) == doctest::Approx(0.0).epsilon(0.1));
	CHECK(altitude(solve_at(2024, 12, 21, 9.3, 90.0).sun) == doctest::Approx(-23.44).epsilon(0.005));
}

TEST_CASE("[Sky][SkyEphemeris] The equinox sun rises east, culminates overhead and sets west") {
	// Solar noon is about 12:07:30 UT on 20 March. The equation of time
	// moves it off 12:00.
	const Vector3 dawn = solve_at(2024, 3, 20, 6.125, 0.0).sun;
	const Vector3 noon = solve_at(2024, 3, 20, 12.125, 0.0).sun;
	const Vector3 dusk = solve_at(2024, 3, 20, 18.125, 0.0).sun;
	CHECK(altitude(noon) > 88.5);
	CHECK(Math::abs(altitude(dawn)) < 1.5);
	CHECK(dawn.x > 0.99);
	CHECK(Math::abs(altitude(dusk)) < 1.5);
	CHECK(dusk.x < -0.99);
}

TEST_CASE("[Sky][SkyEphemeris] London has a bright midsummer night and a low midwinter noon") {
	CHECK(altitude(solve_at(2024, 6, 21, 0.0, 51.5).sun) == doctest::Approx(-15.0).epsilon(0.1));
	CHECK(altitude(solve_at(2024, 12, 21, 12.0, 51.5).sun) == doctest::Approx(15.1).epsilon(0.07));
}

TEST_CASE("[Sky][SkyEphemeris] The moon phase matches known dates") {
	const SkySolution new_moon = solve_at(2024, 1, 11, 11.95, 0.0);
	CHECK(Math::rad_to_deg(new_moon.sun.angle_to(new_moon.moon)) < 8.0);
	CHECK(new_moon.moon_illumination < 0.02);

	const SkySolution first_quarter = solve_at(2024, 1, 18, 3.9, 0.0);
	CHECK(first_quarter.moon_illumination == doctest::Approx(0.5).epsilon(0.04));

	const SkySolution full_moon = solve_at(2024, 1, 25, 17.9, 0.0);
	CHECK(Math::rad_to_deg(full_moon.sun.angle_to(full_moon.moon)) > 172.0);
	CHECK(full_moon.moon_illumination > 0.98);
}

TEST_CASE("[Sky][SkyEphemeris] The celestial pole stands at the latitude, due north") {
	for (const double latitude : { 51.5, 0.0, -33.9, 89.0 }) {
		for (const double hours : { 0.0, 7.3, 16.9 }) {
			const SkySolution solution = solve_at(2024, 5, 5, hours, latitude, 12.0);
			const Vector3 pole = solution.sky_rotation.xform(Vector3(0, 1, 0));
			const double radians = Math::deg_to_rad(latitude);
			CHECK(pole.x == doctest::Approx(0.0).epsilon(0.0001));
			CHECK(pole.y == doctest::Approx(Math::sin(radians)).epsilon(0.0001));
			CHECK(pole.z == doctest::Approx(-Math::cos(radians)).epsilon(0.0001));
		}
	}
}

TEST_CASE("[Sky][SkyEphemeris] The stars return after one sidereal day") {
	const SkyPlace place(51.5, -0.1);
	const double start = SkyEphemeris::day_number(2024, 5, 5, 3.0);
	const Basis before = SkyEphemeris::solve(start, place).sky_rotation;
	const Basis after = SkyEphemeris::solve(start + 360.0 / 360.98564736629, place).sky_rotation;
	CHECK(before.is_equal_approx(after));
	const Basis half_day = SkyEphemeris::solve(start + 0.5, place).sky_rotation;
	CHECK_FALSE(before.is_equal_approx(half_day));
}

TEST_CASE("[Sky][SkyEphemeris] Outputs stay finite and unit length from 1900 to 2100 and at the poles") {
	const double first = SkyEphemeris::day_number(1900, 1, 1, 0.0);
	const double last = SkyEphemeris::day_number(2100, 12, 31, 0.0);
	const SkyPlace places[] = { SkyPlace(90.0, 0.0), SkyPlace(-90.0, 0.0), SkyPlace(51.5, -0.1), SkyPlace(0.0, 180.0) };
	bool all_good = true;
	for (double days = first; days < last; days += 7.3) {
		for (const SkyPlace &place : places) {
			const SkySolution solution = SkyEphemeris::solve(days, place);
			all_good = all_good && solution.sun.is_finite() && solution.moon.is_finite();
			all_good = all_good && solution.sun.is_normalized() && solution.moon.is_normalized();
			all_good = all_good && solution.moon_illumination >= 0.0 && solution.moon_illumination <= 1.0;
			all_good = all_good && solution.sky_rotation.is_orthonormal();
		}
	}
	CHECK(all_good);
}

} // namespace TestSkyEphemeris

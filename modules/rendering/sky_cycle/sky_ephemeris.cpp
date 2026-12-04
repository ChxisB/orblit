/**************************************************************************/
/*  sky_ephemeris.cpp                                                     */

#include "sky_ephemeris.h"

#include "core/math/math_funcs.h"

namespace {

// Right ascension and declination in radians.
struct Equatorial {
	double right_ascension = 0.0;
	double declination = 0.0;
};

double wrap_radians(double in_degrees) {
	return Math::deg_to_rad(Math::fposmod(in_degrees, 360.0));
}

// Newton steps on Kepler's equation. Four are enough for e below 0.1.
double solve_kepler(double in_mean_anomaly, double in_eccentricity) {
	double e = in_mean_anomaly;
	for (int i = 0; i < 4; i++) {
		e -= (e - in_eccentricity * Math::sin(e) - in_mean_anomaly) / (1.0 - in_eccentricity * Math::cos(e));
	}
	return e;
}

double obliquity(double in_days) {
	return Math::deg_to_rad(23.4393 - 3.563e-7 * in_days);
}

// The angle from the perihelion to the body, seen from the focus. The size
// of the orbit does not change it.
double true_anomaly(double in_mean_anomaly, double in_eccentricity) {
	const double eccentric = solve_kepler(in_mean_anomaly, in_eccentricity);
	const double x = Math::cos(eccentric) - in_eccentricity;
	const double y = Math::sqrt(1.0 - in_eccentricity * in_eccentricity) * Math::sin(eccentric);
	return Math::atan2(y, x);
}

// Ecliptic longitude and latitude to right ascension and declination.
Equatorial ecliptic_to_equatorial(double in_longitude, double in_latitude, double in_obliquity) {
	const double x = Math::cos(in_longitude) * Math::cos(in_latitude);
	const double y = Math::sin(in_longitude) * Math::cos(in_latitude);
	const double z = Math::sin(in_latitude);
	const double ye = y * Math::cos(in_obliquity) - z * Math::sin(in_obliquity);
	const double ze = y * Math::sin(in_obliquity) + z * Math::cos(in_obliquity);
	return { Math::atan2(ye, x), Math::atan2(ze, Math::sqrt(x * x + ye * ye)) };
}

Equatorial sun_position(double in_days) {
	const double perihelion = wrap_radians(282.9404 + 4.70935e-5 * in_days);
	const double eccentricity = 0.016709 - 1.151e-9 * in_days;
	const double mean_anomaly = wrap_radians(356.0470 + 0.9856002585 * in_days);
	return ecliptic_to_equatorial(true_anomaly(mean_anomaly, eccentricity) + perihelion, 0.0, obliquity(in_days));
}

// The moon is geocentric. Its orbit is tilted to the ecliptic by the node
// and the inclination.
Equatorial moon_position(double in_days) {
	const double node = wrap_radians(125.1228 - 0.0529538083 * in_days);
	const double inclination = Math::deg_to_rad(5.1454);
	const double perihelion = wrap_radians(318.0634 + 0.1643573223 * in_days);
	const double mean_anomaly = wrap_radians(115.3654 + 13.0649929509 * in_days);
	const double u = true_anomaly(mean_anomaly, 0.0549) + perihelion;
	const double x = Math::cos(node) * Math::cos(u) - Math::sin(node) * Math::sin(u) * Math::cos(inclination);
	const double y = Math::sin(node) * Math::cos(u) + Math::cos(node) * Math::sin(u) * Math::cos(inclination);
	const double z = Math::sin(u) * Math::sin(inclination);
	const double longitude = Math::atan2(y, x);
	const double latitude = Math::atan2(z, Math::sqrt(x * x + y * y));
	return ecliptic_to_equatorial(longitude, latitude, obliquity(in_days));
}

Vector3 equatorial_axes(const Equatorial &in_position) {
	const double c = Math::cos(in_position.declination);
	return Vector3(c * Math::cos(in_position.right_ascension), c * Math::sin(in_position.right_ascension), Math::sin(in_position.declination));
}

// Greenwich mean sidereal time in degrees, from the day number. The day
// number is 1.5 at the J2000 epoch.
double sidereal_degrees(double in_days) {
	return 280.46061837 + 360.98564736629 * (in_days - 1.5);
}

// Turns equatorial axes (X at the equinox, Z at the pole) into the local
// frame at a latitude and a local sidereal time.
Basis equatorial_to_local(double in_latitude, double in_sidereal_radians) {
	const double sl = Math::sin(in_sidereal_radians);
	const double cl = Math::cos(in_sidereal_radians);
	const double sp = Math::sin(in_latitude);
	const double cp = Math::cos(in_latitude);
	return Basis(
			-sl, cl, 0.0,
			cp * cl, cp * sl, sp,
			sp * cl, sp * sl, -cp);
}

// The star frame is the engine frame with Y at the pole. It is the
// equatorial frame turned so that Z becomes Y and Y becomes -Z.
Basis star_to_equatorial() {
	return Basis(
			1, 0, 0,
			0, 0, -1,
			0, 1, 0);
}

double elongation_cosine(const Equatorial &in_a_arg, const Equatorial &in_b_arg) {
	return Math::sin(in_a_arg.declination) * Math::sin(in_b_arg.declination) +
			Math::cos(in_a_arg.declination) * Math::cos(in_b_arg.declination) * Math::cos(in_a_arg.right_ascension - in_b_arg.right_ascension);
}

} // namespace

SkyPlace::SkyPlace(double in_latitude, double in_longitude) :
		latitude(CLAMP(in_latitude, -90.0, 90.0)),
		longitude(Math::fposmod(in_longitude + 180.0, 360.0) - 180.0) {
}

double SkyEphemeris::day_number(int in_year, int in_month, int in_day, double in_ut_hours) {
	// The integer divisions are part of the published formula.
	const int days = 367 * in_year - 7 * (in_year + (in_month + 9) / 12) / 4 + 275 * in_month / 9 + in_day - 730530;
	return days + in_ut_hours / 24.0;
}

SkySolution SkyEphemeris::solve(double in_days, const SkyPlace &in_place_arg) {
	const double latitude = Math::deg_to_rad(in_place_arg.get_latitude());
	const double sidereal = wrap_radians(sidereal_degrees(in_days) + in_place_arg.get_longitude());
	const Basis to_local = equatorial_to_local(latitude, sidereal);
	const Equatorial sun = sun_position(in_days);
	const Equatorial moon = moon_position(in_days);

	SkySolution solution;
	solution.sun = to_local.xform(equatorial_axes(sun)).normalized();
	solution.moon = to_local.xform(equatorial_axes(moon)).normalized();
	solution.moon_illumination = CLAMP(0.5 * (1.0 - elongation_cosine(sun, moon)), 0.0, 1.0);
	solution.sky_rotation = to_local * star_to_equatorial();
	return solution;
}

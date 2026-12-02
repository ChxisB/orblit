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

double wrap_radians(double p_degrees) {
	return Math::deg_to_rad(Math::fposmod(p_degrees, 360.0));
}

// Newton steps on Kepler's equation. Four are enough for e below 0.1.
double solve_kepler(double p_mean_anomaly, double p_eccentricity) {
	double e = p_mean_anomaly;
	for (int i = 0; i < 4; i++) {
		e -= (e - p_eccentricity * Math::sin(e) - p_mean_anomaly) / (1.0 - p_eccentricity * Math::cos(e));
	}
	return e;
}

double obliquity(double p_days) {
	return Math::deg_to_rad(23.4393 - 3.563e-7 * p_days);
}

// The angle from the perihelion to the body, seen from the focus. The size
// of the orbit does not change it.
double true_anomaly(double p_mean_anomaly, double p_eccentricity) {
	const double eccentric = solve_kepler(p_mean_anomaly, p_eccentricity);
	const double x = Math::cos(eccentric) - p_eccentricity;
	const double y = Math::sqrt(1.0 - p_eccentricity * p_eccentricity) * Math::sin(eccentric);
	return Math::atan2(y, x);
}

// Ecliptic longitude and latitude to right ascension and declination.
Equatorial ecliptic_to_equatorial(double p_longitude, double p_latitude, double p_obliquity) {
	const double x = Math::cos(p_longitude) * Math::cos(p_latitude);
	const double y = Math::sin(p_longitude) * Math::cos(p_latitude);
	const double z = Math::sin(p_latitude);
	const double ye = y * Math::cos(p_obliquity) - z * Math::sin(p_obliquity);
	const double ze = y * Math::sin(p_obliquity) + z * Math::cos(p_obliquity);
	return { Math::atan2(ye, x), Math::atan2(ze, Math::sqrt(x * x + ye * ye)) };
}

Equatorial sun_position(double p_days) {
	const double perihelion = wrap_radians(282.9404 + 4.70935e-5 * p_days);
	const double eccentricity = 0.016709 - 1.151e-9 * p_days;
	const double mean_anomaly = wrap_radians(356.0470 + 0.9856002585 * p_days);
	return ecliptic_to_equatorial(true_anomaly(mean_anomaly, eccentricity) + perihelion, 0.0, obliquity(p_days));
}

// The moon is geocentric. Its orbit is tilted to the ecliptic by the node
// and the inclination.
Equatorial moon_position(double p_days) {
	const double node = wrap_radians(125.1228 - 0.0529538083 * p_days);
	const double inclination = Math::deg_to_rad(5.1454);
	const double perihelion = wrap_radians(318.0634 + 0.1643573223 * p_days);
	const double mean_anomaly = wrap_radians(115.3654 + 13.0649929509 * p_days);
	const double u = true_anomaly(mean_anomaly, 0.0549) + perihelion;
	const double x = Math::cos(node) * Math::cos(u) - Math::sin(node) * Math::sin(u) * Math::cos(inclination);
	const double y = Math::sin(node) * Math::cos(u) + Math::cos(node) * Math::sin(u) * Math::cos(inclination);
	const double z = Math::sin(u) * Math::sin(inclination);
	const double longitude = Math::atan2(y, x);
	const double latitude = Math::atan2(z, Math::sqrt(x * x + y * y));
	return ecliptic_to_equatorial(longitude, latitude, obliquity(p_days));
}

Vector3 equatorial_axes(const Equatorial &p_position) {
	const double c = Math::cos(p_position.declination);
	return Vector3(c * Math::cos(p_position.right_ascension), c * Math::sin(p_position.right_ascension), Math::sin(p_position.declination));
}

// Greenwich mean sidereal time in degrees, from the day number. The day
// number is 1.5 at the J2000 epoch.
double sidereal_degrees(double p_days) {
	return 280.46061837 + 360.98564736629 * (p_days - 1.5);
}

// Turns equatorial axes (X at the equinox, Z at the pole) into the local
// frame at a latitude and a local sidereal time.
Basis equatorial_to_local(double p_latitude, double p_sidereal_radians) {
	const double sl = Math::sin(p_sidereal_radians);
	const double cl = Math::cos(p_sidereal_radians);
	const double sp = Math::sin(p_latitude);
	const double cp = Math::cos(p_latitude);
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

double elongation_cosine(const Equatorial &p_a, const Equatorial &p_b) {
	return Math::sin(p_a.declination) * Math::sin(p_b.declination) +
			Math::cos(p_a.declination) * Math::cos(p_b.declination) * Math::cos(p_a.right_ascension - p_b.right_ascension);
}

} // namespace

SkyPlace::SkyPlace(double p_latitude, double p_longitude) :
		latitude(CLAMP(p_latitude, -90.0, 90.0)),
		longitude(Math::fposmod(p_longitude + 180.0, 360.0) - 180.0) {
}

double SkyEphemeris::day_number(int p_year, int p_month, int p_day, double p_ut_hours) {
	// The integer divisions are part of the published formula.
	const int days = 367 * p_year - 7 * (p_year + (p_month + 9) / 12) / 4 + 275 * p_month / 9 + p_day - 730530;
	return days + p_ut_hours / 24.0;
}

SkySolution SkyEphemeris::solve(double p_days, const SkyPlace &p_place) {
	const double latitude = Math::deg_to_rad(p_place.get_latitude());
	const double sidereal = wrap_radians(sidereal_degrees(p_days) + p_place.get_longitude());
	const Basis to_local = equatorial_to_local(latitude, sidereal);
	const Equatorial sun = sun_position(p_days);
	const Equatorial moon = moon_position(p_days);

	SkySolution solution;
	solution.sun = to_local.xform(equatorial_axes(sun)).normalized();
	solution.moon = to_local.xform(equatorial_axes(moon)).normalized();
	solution.moon_illumination = CLAMP(0.5 * (1.0 - elongation_cosine(sun, moon)), 0.0, 1.0);
	solution.sky_rotation = to_local * star_to_equatorial();
	return solution;
}

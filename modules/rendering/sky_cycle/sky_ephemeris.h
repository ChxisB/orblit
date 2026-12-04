/**************************************************************************/
/*  sky_ephemeris.h                                                       */

#pragma once

#include "core/math/basis.h"
#include "core/math/vector3.h"

// Where the sun, the moon and the stars are for a date, a time and a place.
//
// Directions are unit vectors in the engine frame: Y is up, north is -Z and
// east is +X. The math is the published low precision orbital elements for
// the Sun and the Moon, in double. The sun is good to a few hundredths of a
// degree. The moon is geocentric and leaves out the perturbation terms and
// parallax, so it is good to about two degrees. That is plenty for a sky.

// A latitude and a longitude in degrees. Latitude is clamped to +-90 and
// longitude wraps into [-180, 180). East is positive.
class SkyPlace final {
	double latitude = 0.0;
	double longitude = 0.0;

public:
	SkyPlace() = default;
	SkyPlace(double in_latitude, double in_longitude);

	double get_latitude() const { return latitude; }
	double get_longitude() const { return longitude; }
};

struct SkySolution {
	Vector3 sun;
	Vector3 moon;
	// Fraction of the moon's disc that the sun lights, 0 at new and 1 at full.
	real_t moon_illumination = 0;
	// Turns a direction in the fixed stars into a direction in the local frame.
	// In the star frame Y is the celestial pole and X is the March equinox.
	Basis sky_rotation;
};

namespace SkyEphemeris {

// Days since 1999-12-31 00:00 UT, the epoch of the orbital elements. The
// year, month and day are not checked here. SkyCalendar owns that.
double day_number(int in_year, int in_month, int in_day, double in_ut_hours);

SkySolution solve(double in_days, const SkyPlace &in_place_arg);

} // namespace SkyEphemeris

/**************************************************************************/
/*  sky_scatter.cpp                                                       */

#include "sky_scatter.h"

#include "core/math/math_funcs.h"

namespace {

// The sun sets for the sky well before it sets for the eye. The sky is dark
// by -15 degrees and fully lit by 12 degrees, in sine of the height.
constexpr real_t DAY_BEGIN = -0.25;
constexpr real_t DAY_FULL = 0.2;
// Stars and the moon take over past civil twilight, at -17 degrees.
constexpr real_t NIGHT_FULL = -0.3;
constexpr real_t NIGHT_END = -0.05;

constexpr real_t MOON_DAY_SHARE = 0.25;
const Vector3 NIGHT_SKY(0.004, 0.006, 0.014);
const Vector3 MOON_TINT(0.92, 0.9, 0.82);

// Keeps a divide finite when the air has no depth at all.
constexpr real_t NO_DEPTH = 1e-5;

real_t air_mass(real_t in_height_arg) {
	return 1.0 / (MAX(in_height_arg, 0.0) + SkyScatter::AIR_MASS_OFFSET);
}

Vector3 exp_negative(const Vector3 &in_value) {
	return Vector3(Math::exp(-in_value.x), Math::exp(-in_value.y), Math::exp(-in_value.z));
}

// The light that reaches a scatter point has crossed the air above it. For air
// that thins with height the average over a column is (1 - e^-d) / d of the
// light at the ground, where d is the optical depth of the sun's path.
real_t mean_light(real_t in_depth) {
	return in_depth < NO_DEPTH ? 1.0 : (1.0 - Math::exp(-in_depth)) / in_depth;
}

real_t mie_phase(real_t in_cos_angle, real_t in_asymmetry) {
	const real_t g2 = in_asymmetry * in_asymmetry;
	return (1.0 - g2) / Math::pow(1.0 + g2 - 2.0 * in_asymmetry * in_cos_angle, 1.5);
}

// A level ray goes through the most air there is, so the in-scatter along it
// is saturated. The view is side-on to the sun, where the angle term is flat.
Vector3 level_radiance(const Vector3 &in_light, const SkyScatterState &in_air, real_t in_halo) {
	const Vector3 extinction = in_air.rayleigh + in_air.mie * SkyScatter::MIE_EXTINCTION;
	const Vector3 scatter = in_air.rayleigh * 0.75 + in_air.mie * mie_phase(0.0, in_halo);
	const Vector3 reached = Vector3(1, 1, 1) - exp_negative(extinction * air_mass(0.0));
	return in_light * scatter * reached / (extinction + Vector3(NO_DEPTH, NO_DEPTH, NO_DEPTH));
}

} // namespace

SkyScatterState SkyScatter::solve(real_t in_sun_height, const SkyScatterOptions &in_options) {
	SkyScatterState state;
	state.day_amount = Math::smoothstep(DAY_BEGIN, DAY_FULL, in_sun_height);
	state.night_amount = 1.0 - Math::smoothstep(NIGHT_FULL, NIGHT_END, in_sun_height);

	state.rayleigh = Vector3(RAYLEIGH_DEPTH_RED, RAYLEIGH_DEPTH_GREEN, RAYLEIGH_DEPTH_BLUE) * MAX(in_options.air_thickness, 0.0);
	state.mie = Vector3(MIE_DEPTH, MIE_DEPTH, MIE_DEPTH) * MAX(in_options.haze, 0.0);

	// Below the horizon the path stays as long as at the horizon, and the day
	// amount takes the light away.
	const Vector3 sun_depth = (state.rayleigh + state.mie * MIE_EXTINCTION) * air_mass(in_sun_height);
	const Vector3 reaching = exp_negative(sun_depth) * state.day_amount;
	state.light_low = reaching;
	state.light_high = Vector3(mean_light(sun_depth.x), mean_light(sun_depth.y), mean_light(sun_depth.z)) * state.day_amount;
	state.sun_color = reaching * SUN_DISK_GAIN;

	state.night_sky = NIGHT_SKY * state.night_amount;
	state.horizon_color = level_radiance(reaching, state, in_options.sun_halo) + state.night_sky;

	// The moon is seen against the day sky too, only fainter.
	state.moon_color = MOON_TINT * (MOON_GAIN * (MOON_DAY_SHARE + (1.0 - MOON_DAY_SHARE) * state.night_amount));
	return state;
}

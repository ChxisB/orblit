/**************************************************************************/
/*  sky_lighting.cpp                                                      */

#include "sky_lighting.h"

#include "core/math/math_funcs.h"

namespace {

// A light fades out over this many in sine of its height either side of the
// horizon. The disc in the sky is gone at the horizon, so a light must be too.
constexpr real_t HORIZON_BAND = 0.05;

// Exposure at night, against 1 at noon. The night sky is far dimmer than noon.
constexpr real_t NIGHT_EXPOSURE = 3.0;

// Fog scatters this much sun for each unit of haze, up to 1.
constexpr real_t FOG_SUN_SCATTER_PER_HAZE = 0.1;

// Moonlight reads cool against the warm lamps of a night scene.
const Color MOON_LIGHT(0.6, 0.7, 1.0);

real_t above_horizon(real_t in_height_arg) {
	return Math::smoothstep(-HORIZON_BAND, HORIZON_BAND, in_height_arg);
}

} // namespace

SkyLightingState SkyLighting::solve(const SkyScatterState &in_scatter, const SkySolution &in_solution, const SkyLightingOptions &in_options) {
	SkyLightingState state;

	// The light at the ground gives the color. Its strongest channel gives the
	// energy, so the color keeps its hue as the light dims.
	const Vector3 &light = in_scatter.light_low;
	const real_t peak = MAX(light.x, MAX(light.y, light.z));
	if (peak > CMP_EPSILON) {
		state.sun_color = Color(light.x / peak, light.y / peak, light.z / peak);
	}
	state.sun_energy = in_options.sun_energy * peak * above_horizon(in_solution.sun.y);

	state.moon_color = MOON_LIGHT;
	state.moon_energy = in_options.moon_energy * in_solution.moon_illumination * above_horizon(in_solution.moon.y) * in_scatter.night_amount;

	state.ambient_sky_contribution = in_scatter.day_amount;
	state.exposure = Math::lerp(NIGHT_EXPOSURE, real_t(1), in_scatter.day_amount);

	state.fog_color = Color(in_scatter.horizon_color.x, in_scatter.horizon_color.y, in_scatter.horizon_color.z);
	state.fog_sun_scatter = MIN(in_options.haze * FOG_SUN_SCATTER_PER_HAZE, real_t(1));
	state.fog_aerial_perspective = MIN(in_options.haze, real_t(1));
	return state;
}

/**************************************************************************/
/*  test_sky_lighting.h                                                   */

#pragma once

#include "../sky_lighting.h"

#include "tests/test_macros.h"

namespace TestSkyLighting {

static Vector3 direction_at(real_t in_height_arg) {
	return Vector3(0, in_height_arg, Math::sqrt(1.0 - in_height_arg * in_height_arg));
}

// Lighting for a sun and a moon at the given heights.
static SkyLightingState solve_at(real_t in_sun_height, real_t in_moon_height, real_t in_illumination, const SkyLightingOptions &in_options = SkyLightingOptions()) {
	SkySolution solution;
	solution.sun = direction_at(in_sun_height);
	solution.moon = direction_at(in_moon_height);
	solution.moon_illumination = in_illumination;
	SkyScatterOptions scatter_options;
	scatter_options.haze = in_options.haze;
	return SkyLighting::solve(SkyScatter::solve(in_sun_height, scatter_options), solution, in_options);
}

TEST_CASE("[Sky][SkyLighting] The sun lights the day, and the light never grows as the sun sets") {
	CHECK(solve_at(1.0, -1.0, 0.0).sun_energy > 0.8);
	CHECK(solve_at(-0.3, -1.0, 0.0).sun_energy == doctest::Approx(0.0));
	CHECK(solve_at(-1.0, -1.0, 0.0).sun_energy == doctest::Approx(0.0));

	real_t last = 0.0;
	for (int i = 0; i <= 200; i++) {
		const real_t energy = solve_at(-1.0 + i * 0.01, -1.0, 0.0).sun_energy;
		CHECK(energy >= last);
		last = energy;
	}

	SkyLightingOptions options;
	options.sun_energy = 2.5;
	CHECK(solve_at(1.0, -1.0, 0.0, options).sun_energy > 2.0);
}

TEST_CASE("[Sky][SkyLighting] The sun is warmer at the horizon than at noon") {
	const SkyLightingState noon = solve_at(1.0, -1.0, 0.0);
	const SkyLightingState dusk = solve_at(0.08, -1.0, 0.0);
	CHECK(dusk.sun_color.r > dusk.sun_color.b);
	CHECK(dusk.sun_color.b / dusk.sun_color.r < noon.sun_color.b / noon.sun_color.r);
	CHECK(MAX(noon.sun_color.r, MAX(noon.sun_color.g, noon.sun_color.b)) == doctest::Approx(1.0));
}

TEST_CASE("[Sky][SkyLighting] The moon lights the night by its phase and its height") {
	CHECK(solve_at(-1.0, 0.8, 1.0).moon_energy > 0.03);
	CHECK(solve_at(-1.0, 0.8, 0.0).moon_energy == doctest::Approx(0.0));
	CHECK(solve_at(-1.0, 0.8, 0.5).moon_energy == doctest::Approx(0.5 * solve_at(-1.0, 0.8, 1.0).moon_energy));
	CHECK(solve_at(-1.0, -0.5, 1.0).moon_energy == doctest::Approx(0.0));
	// A moon in the day sky gives no light worth casting.
	CHECK(solve_at(1.0, 0.8, 1.0).moon_energy == doctest::Approx(0.0));

	SkyLightingOptions options;
	options.moon_energy = 0.0;
	CHECK(solve_at(-1.0, 0.8, 1.0, options).moon_energy == doctest::Approx(0.0));
}

TEST_CASE("[Sky][SkyLighting] Ambient light, exposure and fog stay in range and follow the sun") {
	real_t last_exposure = 100.0;
	real_t last_contribution = -1.0;
	for (int i = 0; i <= 200; i++) {
		const SkyLightingState state = solve_at(-1.0 + i * 0.01, 0.5, 0.7);
		CHECK(state.ambient_sky_contribution >= 0.0);
		CHECK(state.ambient_sky_contribution <= 1.0);
		CHECK(state.ambient_sky_contribution >= last_contribution);
		CHECK(state.exposure >= 1.0);
		CHECK(state.exposure <= 8.0);
		CHECK(state.exposure <= last_exposure);
		CHECK(Math::is_finite(state.fog_color.r + state.fog_color.g + state.fog_color.b));
		CHECK(Math::is_finite(state.sun_color.r + state.sun_color.g + state.sun_color.b));
		last_exposure = state.exposure;
		last_contribution = state.ambient_sky_contribution;
	}
	CHECK(solve_at(1.0, -1.0, 0.0).exposure == doctest::Approx(1.0));
	CHECK(solve_at(1.0, -1.0, 0.0).ambient_sky_contribution == doctest::Approx(1.0));
	CHECK(solve_at(-1.0, -1.0, 0.0).ambient_sky_contribution == doctest::Approx(0.0));
}

TEST_CASE("[Sky][SkyLighting] Fog takes the colour of the horizon and its haze from the sky") {
	SkySolution noon_solution;
	noon_solution.sun = direction_at(1.0);
	noon_solution.moon = direction_at(-1.0);
	const SkyScatterState scatter = SkyScatter::solve(1.0, SkyScatterOptions());
	const SkyLightingState state = SkyLighting::solve(scatter, noon_solution, SkyLightingOptions());
	CHECK(state.fog_color.r == doctest::Approx(scatter.horizon_color.x));
	CHECK(state.fog_color.g == doctest::Approx(scatter.horizon_color.y));
	CHECK(state.fog_color.b == doctest::Approx(scatter.horizon_color.z));

	// The fog at night is as dark as the sky.
	CHECK(solve_at(-1.0, -1.0, 0.0).fog_color.b < 0.05);

	SkyLightingOptions clear;
	clear.haze = 0.0;
	SkyLightingOptions thick;
	thick.haze = 3.0;
	const SkyLightingState none = solve_at(1.0, -1.0, 0.0, clear);
	const SkyLightingState heavy = solve_at(1.0, -1.0, 0.0, thick);
	CHECK(none.fog_aerial_perspective == doctest::Approx(0.0));
	CHECK(none.fog_sun_scatter == doctest::Approx(0.0));
	CHECK(heavy.fog_aerial_perspective > none.fog_aerial_perspective);
	CHECK(heavy.fog_aerial_perspective <= 1.0);
	CHECK(heavy.fog_sun_scatter > none.fog_sun_scatter);
	CHECK(heavy.fog_sun_scatter <= 1.0);
}

} // namespace TestSkyLighting

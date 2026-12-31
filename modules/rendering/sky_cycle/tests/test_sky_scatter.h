/**************************************************************************/
/*  test_sky_scatter.h                                                    */

#pragma once

#include "../sky_scatter.h"

#include "tests/test_macros.h"

namespace TestSkyScatter {

static bool is_finite_vector(const Vector3 &in_value) {
	return Math::is_finite(in_value.x) && Math::is_finite(in_value.y) && Math::is_finite(in_value.z);
}

static bool is_finite_state(const SkyScatterState &in_state_arg) {
	return is_finite_vector(in_state_arg.rayleigh) && is_finite_vector(in_state_arg.mie) && is_finite_vector(in_state_arg.light_low) && is_finite_vector(in_state_arg.light_high) &&
			is_finite_vector(in_state_arg.sun_color) && is_finite_vector(in_state_arg.horizon_color) && is_finite_vector(in_state_arg.moon_color) &&
			is_finite_vector(in_state_arg.night_sky) && Math::is_finite(in_state_arg.day_amount) && Math::is_finite(in_state_arg.night_amount);
}

TEST_CASE("[Sky][SkyScatter] The sun is near white high up, redder low down and black far below") {
	const SkyScatterOptions options;
	const SkyScatterState high = SkyScatter::solve(1.0, options);
	const SkyScatterState low = SkyScatter::solve(0.05, options);
	const SkyScatterState night = SkyScatter::solve(-0.8, options);

	CHECK(high.sun_color.z / high.sun_color.x > 0.6);
	CHECK(low.sun_color.x > low.sun_color.z);
	CHECK(low.sun_color.z / low.sun_color.x < 0.3 * (high.sun_color.z / high.sun_color.x));
	CHECK(night.sun_color.length() < 1e-4);
}

TEST_CASE("[Sky][SkyScatter] Day and night amounts follow the sun height without a step back") {
	const SkyScatterOptions options;
	CHECK(SkyScatter::solve(1.0, options).day_amount == doctest::Approx(1.0));
	CHECK(SkyScatter::solve(-0.6, options).day_amount == doctest::Approx(0.0));
	CHECK(SkyScatter::solve(-1.0, options).night_amount == doctest::Approx(1.0));
	CHECK(SkyScatter::solve(0.5, options).night_amount == doctest::Approx(0.0));

	real_t last_day = -1.0;
	real_t last_night = 2.0;
	for (int i = 0; i <= 200; i++) {
		const SkyScatterState state = SkyScatter::solve(-1.0 + i * 0.01, options);
		CHECK(state.day_amount >= last_day);
		CHECK(state.night_amount <= last_night);
		last_day = state.day_amount;
		last_night = state.night_amount;
	}
}

TEST_CASE("[Sky][SkyScatter] Light high in the air has crossed less air than light at the ground") {
	const SkyScatterOptions options;
	const SkyScatterState noon = SkyScatter::solve(1.0, options);
	CHECK(noon.light_high.x == doctest::Approx(noon.light_low.x).epsilon(0.1));

	// Near the horizon the ground light has lost its blue. The air above keeps some.
	const SkyScatterState dusk = SkyScatter::solve(0.05, options);
	CHECK(dusk.light_high.x >= dusk.light_low.x);
	CHECK(dusk.light_high.y >= dusk.light_low.y);
	CHECK(dusk.light_high.z > 5.0 * dusk.light_low.z);

	SkyScatterOptions no_air;
	no_air.air_thickness = 0.0;
	no_air.haze = 0.0;
	const SkyScatterState empty = SkyScatter::solve(0.5, no_air);
	CHECK(empty.light_high.x == doctest::Approx(empty.light_low.x));
}

TEST_CASE("[Sky][SkyScatter] Haze scales the Mie term and zero haze removes it") {
	SkyScatterOptions options;
	options.haze = 0.0;
	CHECK(SkyScatter::solve(0.5, options).mie == Vector3());

	options.haze = 1.0;
	const Vector3 clear = SkyScatter::solve(0.5, options).mie;
	options.haze = 2.0;
	const Vector3 hazy = SkyScatter::solve(0.5, options).mie;
	CHECK(clear.x > 0.0);
	CHECK(hazy.x == doctest::Approx(2.0 * clear.x));
}

TEST_CASE("[Sky][SkyScatter] A tighter sun halo leaves less glare side-on to the sun") {
	SkyScatterOptions wide;
	wide.sun_halo = 0.0;
	SkyScatterOptions tight;
	tight.sun_halo = 0.9;
	CHECK(SkyScatterOptions().sun_halo == doctest::Approx(0.76));
	CHECK(SkyScatter::solve(0.5, tight).horizon_color.x < SkyScatter::solve(0.5, wide).horizon_color.x);
	// The sun itself crosses the same air, whatever the shape of the glare.
	CHECK(SkyScatter::solve(0.5, tight).sun_color == SkyScatter::solve(0.5, wide).sun_color);
}

TEST_CASE("[Sky][SkyScatter] Thicker air reddens the low sun and bluens the sky") {
	SkyScatterOptions thin;
	thin.air_thickness = 0.5;
	SkyScatterOptions thick;
	thick.air_thickness = 2.0;

	CHECK(SkyScatter::solve(0.3, thick).rayleigh.z == doctest::Approx(4.0 * SkyScatter::solve(0.3, thin).rayleigh.z));
	CHECK(SkyScatter::solve(0.05, thick).sun_color.z < SkyScatter::solve(0.05, thin).sun_color.z);
}

TEST_CASE("[Sky][SkyScatter] The horizon is bright by day and dark at night") {
	const SkyScatterOptions options;
	const SkyScatterState noon = SkyScatter::solve(0.9, options);
	const SkyScatterState midnight = SkyScatter::solve(-0.9, options);
	CHECK(noon.horizon_color.length() > 10.0 * midnight.horizon_color.length());
	CHECK(midnight.horizon_color.length() > 0.0);
	CHECK(noon.moon_color.length() < midnight.moon_color.length());
}

TEST_CASE("[Sky][SkyScatter] Every value is finite for any sun height and option") {
	for (int i = 0; i <= 40; i++) {
		const real_t height = -1.0 + i * 0.05;
		CHECK(is_finite_state(SkyScatter::solve(height, SkyScatterOptions())));
		SkyScatterOptions none;
		none.air_thickness = 0.0;
		none.haze = 0.0;
		CHECK(is_finite_state(SkyScatter::solve(height, none)));
		SkyScatterOptions heavy;
		heavy.air_thickness = 50.0;
		heavy.haze = 50.0;
		CHECK(is_finite_state(SkyScatter::solve(height, heavy)));
	}
}

} // namespace TestSkyScatter

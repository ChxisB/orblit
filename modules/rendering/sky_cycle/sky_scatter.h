/**************************************************************************/
/*  sky_scatter.h                                                         */

#pragma once

#include "core/math/vector3.h"

// What the air does to sunlight, for one sun height. It is single scattering
// with a Rayleigh term and a Mie term, in the form the sky shader uses per
// pixel. The shader holds the per-pixel half. This holds what changes only
// when the sun moves, so the shader gets a few numbers and no loops.
//
// Colors are vectors of linear red, green and blue.

struct SkyScatterOptions {
	// Scales the Rayleigh term. 1 is clean air at sea level.
	real_t air_thickness = 1.0;
	// Scales the Mie term. 0 is no haze and 1 is a clear day.
	real_t haze = 1.0;
	// Henyey-Greenstein asymmetry of the haze. Near 1 is a tight glare.
	real_t sun_halo = DEFAULT_SUN_HALO;

	static constexpr real_t DEFAULT_SUN_HALO = 0.76;
};

struct SkyScatterState {
	// Optical depth of the air straight up, per channel. Rayleigh is the blue
	// of the sky and Mie is the glare around the sun.
	Vector3 rayleigh;
	Vector3 mie;
	// The sunlight that reaches a scatter point at the ground, and the average
	// over the air straight above it. Both are scaled by `day_amount`.
	Vector3 light_low;
	Vector3 light_high;
	// The sun disc after the air it crosses.
	Vector3 sun_color;
	// The sky just above a flat horizon, side-on to the sun.
	Vector3 horizon_color;
	// The moon disc at full phase.
	Vector3 moon_color;
	// The faint light of a sky with no sun and no moon.
	Vector3 night_sky;
	// 1 in full day and 0 in deep night.
	real_t day_amount = 0;
	// 1 in deep night and 0 in day.
	real_t night_amount = 0;
};

struct SkyScatter {
	// Scattering coefficient per meter at sea level, times the scale height.
	// The red, green and blue wavelengths are 680, 550 and 440 nm.
	static constexpr double RAYLEIGH_DEPTH_RED = 5.8e-6 * 8000.0;
	static constexpr double RAYLEIGH_DEPTH_GREEN = 13.5e-6 * 8000.0;
	static constexpr double RAYLEIGH_DEPTH_BLUE = 33.1e-6 * 8000.0;
	static constexpr double MIE_DEPTH = 21e-6 * 1200.0;
	// Mie extinction is the scattering and a little absorption.
	static constexpr double MIE_EXTINCTION = 1.1;
	// The air mass of a ray is 1 / (height + AIR_MASS_OFFSET). It is within a
	// tenth of the Kasten-Young value, and it needs no trigonometry per pixel.
	static constexpr double AIR_MASS_OFFSET = 0.025;
	// The disc is far brighter than the sky around it.
	static constexpr double SUN_DISK_GAIN = 30.0;
	static constexpr double MOON_GAIN = 1.5;

	// `in_sun_height` is the Y of the unit vector to the sun, from -1 to 1.
	[[nodiscard]] static SkyScatterState solve(real_t in_sun_height, const SkyScatterOptions &in_options);
};

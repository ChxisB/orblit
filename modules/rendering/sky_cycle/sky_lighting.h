/**************************************************************************/
/*  sky_lighting.h                                                        */

#pragma once

#include "sky_ephemeris.h"
#include "sky_scatter.h"

#include "core/math/color.h"

// What the sky does to the lit world, for one sun and one moon. The sun light
// has the color of the sun after the air it crossed, so a low sun is red and
// the shadows it throws are long. Everything is a smooth function of the sun
// height. Nothing tweens and nothing keeps state.

struct SkyLightingOptions {
	// Multiplies the sun light. The light at noon is a little under this.
	real_t sun_energy = 1.0;
	// The light of a full moon high in the sky at night.
	real_t moon_energy = 0.06;
	// The same haze the scatter used. It sets how much the fog scatters.
	real_t haze = 1.0;
	// 1 when cloud covers the whole sky. It stops most of the direct light.
	real_t overcast = 0.0;
};

struct SkyLightingState {
	Color sun_color = Color(1, 1, 1);
	real_t sun_energy = 0;
	Color moon_color = Color(1, 1, 1);
	real_t moon_energy = 0;
	// 1 when the ambient light is all sky and 0 when it is all the night color.
	real_t ambient_sky_contribution = 1;
	// The eye opens up as the light goes. 1 in full day.
	real_t exposure = 1;
	Color fog_color;
	real_t fog_sun_scatter = 0;
	real_t fog_aerial_perspective = 0;
};

namespace SkyLighting {

[[nodiscard]] SkyLightingState solve(const SkyScatterState &in_scatter, const SkySolution &in_solution, const SkyLightingOptions &in_options);

} // namespace SkyLighting

/**************************************************************************/
/*  volumetric_fog_fallback.h                                             */

#pragma once

#include "core/math/color.h"
#include "core/math/math_funcs.h"

// A renderer tier with no froxel grid draws volumetric fog as depth fog. The far end of the fog
// length gets the opacity the froxels would build up there. Colour is flat and unlit.
struct VolumetricFogFallback final {
	// A concave ramp. The smoothstep of depth fog starts flat, and real fog does not.
	static constexpr float DEPTH_CURVE = 0.5f;
	// The depth fog shader needs an end that is larger than its begin by this much.
	static constexpr float MIN_LENGTH = 0.01f;

	const float opacity;
	const float length;
	const Color color;

	VolumetricFogFallback(float in_density, float in_length_arg, const Color &in_albedo, const Color &in_emission, float in_emission_energy) :
			opacity(1.0f - Math::exp(-MAX(in_density, 0.0f) * MAX(in_length_arg, MIN_LENGTH))),
			length(MAX(in_length_arg, MIN_LENGTH)),
			color(MAX(in_albedo.r + in_emission.r * in_emission_energy, 0.0f), MAX(in_albedo.g + in_emission.g * in_emission_energy, 0.0f), MAX(in_albedo.b + in_emission.b * in_emission_energy, 0.0f)) {}
};

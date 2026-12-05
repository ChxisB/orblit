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

	VolumetricFogFallback(float p_density, float p_length, const Color &p_albedo, const Color &p_emission, float p_emission_energy) :
			opacity(1.0f - Math::exp(-MAX(p_density, 0.0f) * MAX(p_length, MIN_LENGTH))),
			length(MAX(p_length, MIN_LENGTH)),
			color(MAX(p_albedo.r + p_emission.r * p_emission_energy, 0.0f), MAX(p_albedo.g + p_emission.g * p_emission_energy, 0.0f), MAX(p_albedo.b + p_emission.b * p_emission_energy, 0.0f)) {}
};

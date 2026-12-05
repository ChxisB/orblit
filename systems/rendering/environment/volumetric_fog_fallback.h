/**************************************************************************/
/*  volumetric_fog_fallback.h                                             */

#pragma once

#include "core/math/color.h"
#include "core/math/math_funcs.h"

// A renderer tier with no froxel grid draws volumetric fog as depth fog. The far end of the fog
// length gets the opacity the froxels would build up there. The colour is flat. Directional
// lights and ambient light set its brightness, as they do in the froxels. Shadows and distance
// do not change it.
struct VolumetricFogFallback final {
	struct Inputs {
		float density = 0.0f;
		float length = 0.0f;
		Color albedo;
		Color emission;
		float emission_energy = 0.0f;
		// Light colour times energy, summed over the directional lights, before the phase function.
		Color sun;
		// Ambient colour times energy times the ambient inject setting.
		Color ambient;
	};

	// A concave ramp. The smoothstep of depth fog starts flat, and real fog does not.
	static constexpr float DEPTH_CURVE = 0.5f;
	// The depth fog shader needs an end that is larger than its begin by this much.
	static constexpr float MIN_LENGTH = 0.01f;
	// The froxels weigh a light by a phase function that averages 1 / (4 pi) over all view
	// directions. Depth fog has no view direction, so it uses the average.
	static constexpr float SUN_PHASE = 0.0795774715f;

	const float opacity;
	const float length;
	const Color color;

	explicit VolumetricFogFallback(const Inputs &in_inputs) :
			opacity(1.0f - Math::exp(-MAX(in_inputs.density, 0.0f) * MAX(in_inputs.length, MIN_LENGTH))),
			length(MAX(in_inputs.length, MIN_LENGTH)),
			color(shade(in_inputs)) {}

private:
	static Color shade(const Inputs &in_inputs) {
		const Color lit = in_inputs.albedo * (in_inputs.sun * SUN_PHASE + in_inputs.ambient) + in_inputs.emission * in_inputs.emission_energy;
		return Color(MAX(lit.r, 0.0f), MAX(lit.g, 0.0f), MAX(lit.b, 0.0f));
	}
};

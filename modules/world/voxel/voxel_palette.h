/**************************************************************************/
/*  voxel_palette.h                                                       */

#pragma once

#include "core/math/color.h"
#include "core/math/math_funcs.h"
#include "core/math/vector3.h"
#include "core/object/ref_counted.h"
#include "scene/resources/gradient.h"

// The color of a face of the ground: a gradient read over a range of heights, and a cliff color
// for faces that lean past a slope limit. A gradient with constant interpolation gives hard
// bands. The settings are made valid on construction, so a palette never has an empty range.
class VoxelPalette {
public:
	struct Options {
		Ref<Gradient> gradient;
		float min_height = 0.0f;
		float max_height = 64.0f;
		Color cliff_color = Color(0.45f, 0.42f, 0.4f);
		// The angle in degrees between a face and level ground, past which the face is a cliff.
		float cliff_slope = 50.0f;
	};

private:
	Ref<Gradient> gradient;
	float min_height;
	float height_span;
	Color cliff_color;
	// A face whose normal points up less than this is a cliff.
	float min_up;

	static float finite_or(float in_value, float in_fallback) { return Math::is_finite(in_value) ? in_value : in_fallback; }

public:
	explicit VoxelPalette(const Options &in_options) :
			gradient(in_options.gradient),
			min_height(finite_or(in_options.min_height, 0.0f)),
			height_span(MAX(finite_or(in_options.max_height, 0.0f) - min_height, 1e-3f)),
			cliff_color(in_options.cliff_color),
			min_up(Math::cos(Math::deg_to_rad(CLAMP(finite_or(in_options.cliff_slope, 50.0f), 0.0f, 90.0f)))) {}

	// A height outside the range takes the color at the nearer end. A palette with no gradient
	// gives white for ground that is not a cliff.
	Color get_color(float in_height_arg, const Vector3 &in_normal) const {
		if (in_normal.y < min_up) {
			return cliff_color;
		}
		if (gradient.is_null()) {
			return Color(1, 1, 1);
		}
		return gradient->get_color_at_offset(CLAMP((in_height_arg - min_height) / height_span, 0.0f, 1.0f));
	}
};

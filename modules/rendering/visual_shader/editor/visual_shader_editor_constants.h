/**************************************************************************/
/*  visual_shader_editor_constants.h                                       */

#pragma once

#include "core/math/math_defs.h"
#include "core/string/ustring.h"

struct FloatConstantDef {
	String name;
	float value = 0;
	const char *desc_key;
};

inline const FloatConstantDef float_constant_defs[] = {
	{ "E", Math::E, TTRC("E constant (2.718282). Represents the base of the natural logarithm.") },
	{ "Epsilon", CMP_EPSILON, TTRC("Epsilon constant (0.00001). Smallest possible scalar number.") },
	{ "Phi", 1.618034f, TTRC("Phi constant (1.618034). Golden ratio.") },
	{ "Pi/4", Math::PI / 4, TTRC("Pi/4 constant (0.785398) or 45 degrees.") },
	{ "Pi/2", Math::PI / 2, TTRC("Pi/2 constant (1.570796) or 90 degrees.") },
	{ "Pi", Math::PI, TTRC("Pi constant (3.141593) or 180 degrees.") },
	{ "Tau", Math::TAU, TTRC("Tau constant (6.283185) or 360 degrees.") },
	{ "Sqrt2", Math::SQRT2, TTRC("Sqrt2 constant (1.414214). Square root of 2.") }
};

inline constexpr int MAX_FLOAT_CONST_DEFS = std_size(float_constant_defs);

inline const String vector_expanded_name[4] = { "red", "green", "blue", "alpha" };

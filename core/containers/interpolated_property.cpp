/**************************************************************************/
/*  interpolated_property.cpp                                             */

#include "interpolated_property.h"

#include "core/math/vector2.h"

namespace InterpolatedPropertyFuncs {

float lerp(float in_a_arg, float in_b_arg, float in_fraction) {
	return Math::lerp(in_a_arg, in_b_arg, in_fraction);
}

double lerp(double in_a_arg, double in_b_arg, float in_fraction) {
	return Math::lerp(in_a_arg, in_b_arg, (double)in_fraction);
}

Vector2 lerp(const Vector2 &in_a_arg, const Vector2 &in_b_arg, float in_fraction) {
	return in_a_arg.lerp(in_b_arg, in_fraction);
}

} //namespace InterpolatedPropertyFuncs

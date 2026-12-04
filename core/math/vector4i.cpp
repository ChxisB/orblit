/**************************************************************************/
/*  vector4i.cpp                                                          */

#include "vector4i.h"

#include "core/math/vector4.h"
#include "core/string/ustring.h"

Vector4i::Axis Vector4i::min_axis_index() const {
	uint32_t min_index = 0;
	int32_t min_value = x;
	for (uint32_t i = 1; i < 4; i++) {
		if (operator[](i) <= min_value) {
			min_index = i;
			min_value = operator[](i);
		}
	}
	return Vector4i::Axis(min_index);
}

Vector4i::Axis Vector4i::max_axis_index() const {
	uint32_t max_index = 0;
	int32_t max_value = x;
	for (uint32_t i = 1; i < 4; i++) {
		if (operator[](i) > max_value) {
			max_index = i;
			max_value = operator[](i);
		}
	}
	return Vector4i::Axis(max_index);
}

Vector4i Vector4i::clamp(const Vector4i &in_min, const Vector4i &in_max) const {
	return Vector4i(
			CLAMP(x, in_min.x, in_max.x),
			CLAMP(y, in_min.y, in_max.y),
			CLAMP(z, in_min.z, in_max.z),
			CLAMP(w, in_min.w, in_max.w));
}

Vector4i Vector4i::clampi(int32_t in_min, int32_t in_max) const {
	return Vector4i(
			CLAMP(x, in_min, in_max),
			CLAMP(y, in_min, in_max),
			CLAMP(z, in_min, in_max),
			CLAMP(w, in_min, in_max));
}

Vector4i Vector4i::snapped(const Vector4i &in_step_arg) const {
	return Vector4i(
			Math::snapped(x, in_step_arg.x),
			Math::snapped(y, in_step_arg.y),
			Math::snapped(z, in_step_arg.z),
			Math::snapped(w, in_step_arg.w));
}

Vector4i Vector4i::snappedi(int32_t in_step_arg) const {
	return Vector4i(
			Math::snapped(x, in_step_arg),
			Math::snapped(y, in_step_arg),
			Math::snapped(z, in_step_arg),
			Math::snapped(w, in_step_arg));
}

Vector4i::operator String() const {
	return "(" + itos(x) + ", " + itos(y) + ", " + itos(z) + ", " + itos(w) + ")";
}

Vector4i::operator Vector4() const {
	return Vector4(x, y, z, w);
}

static_assert(sizeof(Vector4i) == 4 * sizeof(int32_t));

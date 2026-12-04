/**************************************************************************/
/*  vector3i.cpp                                                          */

#include "vector3i.h"

#include "core/math/vector3.h"
#include "core/string/ustring.h"

Vector3i::Axis Vector3i::min_axis_index() const {
	return x < y ? (x < z ? Vector3i::AXIS_X : Vector3i::AXIS_Z) : (y < z ? Vector3i::AXIS_Y : Vector3i::AXIS_Z);
}

Vector3i::Axis Vector3i::max_axis_index() const {
	return x < y ? (y < z ? Vector3i::AXIS_Z : Vector3i::AXIS_Y) : (x < z ? Vector3i::AXIS_Z : Vector3i::AXIS_X);
}

Vector3i Vector3i::clamp(const Vector3i &in_min, const Vector3i &in_max) const {
	return Vector3i(
			CLAMP(x, in_min.x, in_max.x),
			CLAMP(y, in_min.y, in_max.y),
			CLAMP(z, in_min.z, in_max.z));
}

Vector3i Vector3i::clampi(int32_t in_min, int32_t in_max) const {
	return Vector3i(
			CLAMP(x, in_min, in_max),
			CLAMP(y, in_min, in_max),
			CLAMP(z, in_min, in_max));
}

Vector3i Vector3i::snapped(const Vector3i &in_step_arg) const {
	return Vector3i(
			Math::snapped(x, in_step_arg.x),
			Math::snapped(y, in_step_arg.y),
			Math::snapped(z, in_step_arg.z));
}

Vector3i Vector3i::snappedi(int32_t in_step_arg) const {
	return Vector3i(
			Math::snapped(x, in_step_arg),
			Math::snapped(y, in_step_arg),
			Math::snapped(z, in_step_arg));
}

Vector3i::operator String() const {
	return "(" + itos(x) + ", " + itos(y) + ", " + itos(z) + ")";
}

Vector3i::operator Vector3() const {
	return Vector3(x, y, z);
}

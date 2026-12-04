/**************************************************************************/
/*  vector2i.cpp                                                          */

#include "vector2i.h"

#include "core/math/vector2.h"
#include "core/string/ustring.h"

Vector2i Vector2i::clamp(const Vector2i &in_min, const Vector2i &in_max) const {
	return Vector2i(
			CLAMP(x, in_min.x, in_max.x),
			CLAMP(y, in_min.y, in_max.y));
}

Vector2i Vector2i::clampi(int32_t in_min, int32_t in_max) const {
	return Vector2i(
			CLAMP(x, in_min, in_max),
			CLAMP(y, in_min, in_max));
}

Vector2i Vector2i::snapped(const Vector2i &in_step_arg) const {
	return Vector2i(
			Math::snapped(x, in_step_arg.x),
			Math::snapped(y, in_step_arg.y));
}

Vector2i Vector2i::snappedi(int32_t in_step_arg) const {
	return Vector2i(
			Math::snapped(x, in_step_arg),
			Math::snapped(y, in_step_arg));
}

int64_t Vector2i::length_squared() const {
	return x * (int64_t)x + y * (int64_t)y;
}

double Vector2i::length() const {
	return Math::sqrt((double)length_squared());
}

Vector2i::operator String() const {
	return "(" + itos(x) + ", " + itos(y) + ")";
}

Vector2i::operator Vector2() const {
	return Vector2((int32_t)x, (int32_t)y);
}

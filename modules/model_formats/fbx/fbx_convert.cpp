/**************************************************************************/
/*  fbx_convert.cpp                                                       */

#include "fbx_convert.h"

namespace FBXConvert {

String to_string(const ufbx_string &in_string) {
	// The length is explicit, so a name is not cut at an embedded zero.
	return String::utf8(in_string.data, (int)in_string.length);
}

Vector2 to_vector2(const ufbx_vec2 &in_vector) {
	return Vector2(real_t(in_vector.x), real_t(in_vector.y));
}

Vector3 to_vector3(const ufbx_vec3 &in_vector) {
	return Vector3(real_t(in_vector.x), real_t(in_vector.y), real_t(in_vector.z));
}

Color to_color(const ufbx_vec4 &in_vector) {
	return Color(real_t(in_vector.x), real_t(in_vector.y), real_t(in_vector.z), real_t(in_vector.w));
}

Quaternion to_quaternion(const ufbx_quat &in_quaternion) {
	return Quaternion(real_t(in_quaternion.x), real_t(in_quaternion.y), real_t(in_quaternion.z), real_t(in_quaternion.w));
}

Transform3D to_transform(const ufbx_transform &in_transform) {
	Transform3D transform;
	transform.basis.set_quaternion_scale(to_quaternion(in_transform.rotation), to_vector3(in_transform.scale));
	transform.origin = to_vector3(in_transform.translation);
	return transform;
}

Transform3D to_transform(const ufbx_matrix &in_matrix) {
	// The parser stores four columns. The last is the translation.
	Transform3D transform;
	for (int column = 0; column < 3; column++) {
		transform.basis.set_column(column, to_vector3(in_matrix.cols[column]));
	}
	transform.origin = to_vector3(in_matrix.cols[3]);
	return transform;
}

} // namespace FBXConvert

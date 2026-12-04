/**************************************************************************/
/*  jolt_type_conversions.h                                               */

#pragma once

#include "core/math/aabb.h"
#include "core/math/color.h"
#include "core/math/plane.h"
#include "core/math/quaternion.h"
#include "core/math/transform_spatial.h"
#include "core/string/ustring.h"

#include <Jolt/Jolt.h>

#include <Jolt/Core/Color.h>
#include <Jolt/Geometry/AABox.h>
#include <Jolt/Geometry/Plane.h>
#include <Jolt/Math/Mat44.h>
#include <Jolt/Math/Quat.h>
#include <Jolt/Math/Vec3.h>

_FORCE_INLINE_ Vector3 to_orblit(const JPH::Vec3 &in_vec_arg) {
	return Vector3((real_t)in_vec_arg.GetX(), (real_t)in_vec_arg.GetY(), (real_t)in_vec_arg.GetZ());
}

_FORCE_INLINE_ Vector3 to_orblit(const JPH::DVec3 &in_vec_arg) {
	return Vector3((real_t)in_vec_arg.GetX(), (real_t)in_vec_arg.GetY(), (real_t)in_vec_arg.GetZ());
}

_FORCE_INLINE_ Basis to_orblit(const JPH::Quat &in_quat) {
	return Basis(Quaternion(in_quat.GetX(), in_quat.GetY(), in_quat.GetZ(), in_quat.GetW()));
}

_FORCE_INLINE_ Transform3D to_orblit(const JPH::Mat44 &in_mat) {
	return Transform3D(
			Vector3(in_mat(0, 0), in_mat(1, 0), in_mat(2, 0)),
			Vector3(in_mat(0, 1), in_mat(1, 1), in_mat(2, 1)),
			Vector3(in_mat(0, 2), in_mat(1, 2), in_mat(2, 2)),
			Vector3(in_mat(0, 3), in_mat(1, 3), in_mat(2, 3)));
}

_FORCE_INLINE_ Color to_orblit(const JPH::Color &in_color) {
	const float r = (float)in_color.r;
	const float g = (float)in_color.g;
	const float b = (float)in_color.b;
	const float a = (float)in_color.a;

	return Color(
			r == 0.0f ? 0.0f : 255.0f / r,
			g == 0.0f ? 0.0f : 255.0f / g,
			b == 0.0f ? 0.0f : 255.0f / b,
			a == 0.0f ? 0.0f : 255.0f / a);
}

_FORCE_INLINE_ String to_orblit(const JPH::String &in_str) {
	return String::utf8(in_str.c_str(), (int)in_str.length());
}

_FORCE_INLINE_ AABB to_orblit(const JPH::AABox &in_aabb_arg) {
	return AABB(to_orblit(in_aabb_arg.mMin), to_orblit(in_aabb_arg.mMax - in_aabb_arg.mMin));
}

_FORCE_INLINE_ Plane to_orblit(const JPH::Plane &in_plane) {
	return Plane(to_orblit(in_plane.GetNormal()), (real_t)in_plane.GetConstant());
}

_FORCE_INLINE_ JPH::Vec3 to_jolt(const Vector3 &in_vec_arg) {
	return JPH::Vec3((float)in_vec_arg.x, (float)in_vec_arg.y, (float)in_vec_arg.z);
}

_FORCE_INLINE_ JPH::Quat to_jolt(const Quaternion &in_quat) {
	return JPH::Quat((float)in_quat.x, (float)in_quat.y, (float)in_quat.z, (float)in_quat.w);
}

_FORCE_INLINE_ JPH::Quat to_jolt(const Basis &in_basis) {
	return to_jolt(in_basis.get_quaternion().normalized());
}

_FORCE_INLINE_ JPH::Mat44 to_jolt(const Transform3D &in_transform) {
	const Basis &b = in_transform.basis;
	const Vector3 &o = in_transform.origin;

	return JPH::Mat44(
			JPH::Vec4(b[0][0], b[1][0], b[2][0], 0.0f),
			JPH::Vec4(b[0][1], b[1][1], b[2][1], 0.0f),
			JPH::Vec4(b[0][2], b[1][2], b[2][2], 0.0f),
			JPH::Vec3(o.x, o.y, o.z));
}

_FORCE_INLINE_ JPH::Color to_jolt(const Color &in_color) {
	return JPH::Color((JPH::uint32)in_color.to_abgr32());
}

_FORCE_INLINE_ JPH::String to_jolt(const String &in_str) {
	const CharString str_utf8 = in_str.utf8();
	return JPH::String(str_utf8.get_data(), (size_t)str_utf8.length());
}

_FORCE_INLINE_ JPH::AABox to_jolt(const AABB &in_aabb_arg) {
	return JPH::AABox(to_jolt(in_aabb_arg.position), to_jolt(in_aabb_arg.position + in_aabb_arg.size));
}

_FORCE_INLINE_ JPH::Plane to_jolt(const Plane &in_plane) {
	return JPH::Plane(to_jolt(in_plane.normal), (float)-in_plane.d);
}

_FORCE_INLINE_ JPH::RVec3 to_jolt_r(const Vector3 &in_vec_arg) {
	return JPH::RVec3(in_vec_arg.x, in_vec_arg.y, in_vec_arg.z);
}

_FORCE_INLINE_ JPH::RMat44 to_jolt_r(const Transform3D &in_transform) {
	const Basis &b = in_transform.basis;
	const Vector3 &o = in_transform.origin;

	return JPH::RMat44(
			JPH::Vec4(b[0][0], b[1][0], b[2][0], 0.0f),
			JPH::Vec4(b[0][1], b[1][1], b[2][1], 0.0f),
			JPH::Vec4(b[0][2], b[1][2], b[2][2], 0.0f),
			JPH::RVec3(o.x, o.y, o.z));
}

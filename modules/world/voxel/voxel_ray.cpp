/**************************************************************************/
/*  voxel_ray.cpp                                                         */

#include "voxel_ray.h"

float VoxelRay::refine(const VoxelField &in_field, const Vector3 &in_origin, const Vector3 &in_direction, float in_outside, float in_inside) {
	for (int i = 0; i < REFINE_STEPS; i++) {
		const float middle = (in_outside + in_inside) * 0.5f;
		if (in_field.get_distance(in_origin + in_direction * middle) > 0.0f) {
			in_outside = middle;
		} else {
			in_inside = middle;
		}
	}
	return in_inside;
}

float VoxelRay::find_crossing(const VoxelField &in_field, const Vector3 &in_origin, const Vector3 &in_direction, float in_length_arg) {
	float distance = in_field.get_distance(in_origin);
	if (!(distance > 0.0f)) {
		return Math::is_nan(distance) ? MISS : 0.0f;
	}
	float behind = 0.0f;
	for (int i = 0; i < MAX_STEPS && behind < in_length_arg; i++) {
		const float ahead = MIN(behind + CLAMP(distance * 0.5f, MIN_STEP, MAX_STEP), in_length_arg);
		distance = in_field.get_distance(in_origin + in_direction * ahead);
		if (Math::is_nan(distance)) {
			return MISS;
		}
		if (distance <= 0.0f) {
			return refine(in_field, in_origin, in_direction, behind, ahead);
		}
		behind = ahead;
	}
	return MISS;
}

Vector3 VoxelRay::get_normal(const VoxelField &in_field, const Vector3 &in_point) {
	constexpr float h = NORMAL_STEP;
	const Vector3 gradient(
			in_field.get_distance(in_point + Vector3(h, 0, 0)) - in_field.get_distance(in_point - Vector3(h, 0, 0)),
			in_field.get_distance(in_point + Vector3(0, h, 0)) - in_field.get_distance(in_point - Vector3(0, h, 0)),
			in_field.get_distance(in_point + Vector3(0, 0, h)) - in_field.get_distance(in_point - Vector3(0, 0, h)));
	// The negated test also covers a sample that is not loaded, which gives NaN.
	if (!(gradient.length_squared() > CMP_EPSILON2)) {
		return Vector3(0, 1, 0);
	}
	return gradient.normalized();
}

VoxelRayHit VoxelRay::cast(const VoxelField &in_field, const Vector3 &in_origin, const Vector3 &in_direction, float in_length_arg) {
	VoxelRayHit result;
	const float crossing = find_crossing(in_field, in_origin, in_direction, in_length_arg);
	if (crossing < 0.0f) {
		return result;
	}
	result.hit = true;
	result.distance = crossing;
	result.position = in_origin + in_direction * crossing;
	result.normal = get_normal(in_field, result.position);
	return result;
}

/**************************************************************************/
/*  voxel_ray.cpp                                                         */

#include "voxel_ray.h"

float VoxelRay::refine(const VoxelField &p_field, const Vector3 &p_origin, const Vector3 &p_direction, float p_outside, float p_inside) {
	for (int i = 0; i < REFINE_STEPS; i++) {
		const float middle = (p_outside + p_inside) * 0.5f;
		if (p_field.get_distance(p_origin + p_direction * middle) > 0.0f) {
			p_outside = middle;
		} else {
			p_inside = middle;
		}
	}
	return p_inside;
}

float VoxelRay::find_crossing(const VoxelField &p_field, const Vector3 &p_origin, const Vector3 &p_direction, float p_length) {
	float distance = p_field.get_distance(p_origin);
	if (!(distance > 0.0f)) {
		return Math::is_nan(distance) ? MISS : 0.0f;
	}
	float behind = 0.0f;
	for (int i = 0; i < MAX_STEPS && behind < p_length; i++) {
		const float ahead = MIN(behind + CLAMP(distance * 0.5f, MIN_STEP, MAX_STEP), p_length);
		distance = p_field.get_distance(p_origin + p_direction * ahead);
		if (Math::is_nan(distance)) {
			return MISS;
		}
		if (distance <= 0.0f) {
			return refine(p_field, p_origin, p_direction, behind, ahead);
		}
		behind = ahead;
	}
	return MISS;
}

Vector3 VoxelRay::get_normal(const VoxelField &p_field, const Vector3 &p_point) {
	constexpr float h = NORMAL_STEP;
	const Vector3 gradient(
			p_field.get_distance(p_point + Vector3(h, 0, 0)) - p_field.get_distance(p_point - Vector3(h, 0, 0)),
			p_field.get_distance(p_point + Vector3(0, h, 0)) - p_field.get_distance(p_point - Vector3(0, h, 0)),
			p_field.get_distance(p_point + Vector3(0, 0, h)) - p_field.get_distance(p_point - Vector3(0, 0, h)));
	// The negated test also covers a sample that is not loaded, which gives NaN.
	if (!(gradient.length_squared() > CMP_EPSILON2)) {
		return Vector3(0, 1, 0);
	}
	return gradient.normalized();
}

VoxelRayHit VoxelRay::cast(const VoxelField &p_field, const Vector3 &p_origin, const Vector3 &p_direction, float p_length) {
	VoxelRayHit result;
	const float crossing = find_crossing(p_field, p_origin, p_direction, p_length);
	if (crossing < 0.0f) {
		return result;
	}
	result.hit = true;
	result.distance = crossing;
	result.position = p_origin + p_direction * crossing;
	result.normal = get_normal(p_field, result.position);
	return result;
}

/**************************************************************************/
/*  shot_math.h                                                           */

#pragma once

#include "core/math/basis.h"
#include "core/math/math_funcs.h"
#include "core/math/transform_spatial.h"
#include "core/math/vector3.h"

// How much of a blend has passed, from 0 to 1. A blend with no length is already over.
// MSVC reports a divide by 0 here after inlining a duration it cannot see is positive.
ORBLIT_MSVC_WARNING_PUSH_AND_IGNORE(4723)
[[nodiscard]] inline float blend_progress(float p_elapsed, float p_duration) {
	return p_duration <= 0.0f ? 1.0f : CLAMP(p_elapsed / p_duration, 0.0f, 1.0f);
}
ORBLIT_MSVC_WARNING_POP

// The aim that faces a target, or the current aim when the target is on the camera.
[[nodiscard]] inline Basis look_goal(const Basis &p_current, const Vector3 &p_from, const Vector3 &p_to) {
	const Vector3 direction = p_to - p_from;
	if (direction.length_squared() <= CMP_EPSILON2) {
		return p_current;
	}
	const Vector3 forward = direction.normalized();
	// Straight up or down leaves the roll open, and an up vector along the view makes the basis undefined.
	const Vector3 up = Math::abs(forward.dot(Vector3::UP)) > 0.999f ? Vector3::FORWARD : Vector3::UP;
	return Basis::looking_at(forward, up);
}

// Where a shot stands in the contest for the camera. Stamps are unique, so two ranks are never equal.
struct ShotRank {
	int priority = 0;
	uint64_t stamp = 0;
};

// A higher priority wins. On a tie the shot that was enabled later wins, so enabling a shot takes the view.
[[nodiscard]] inline bool outranks(const ShotRank &p_a, const ShotRank &p_b) {
	return p_a.priority != p_b.priority ? p_a.priority > p_b.priority : p_a.stamp > p_b.stamp;
}

// What a camera shows: where it stands, which way it faces and how wide it sees.
struct ShotPose {
	Transform3D transform;
	float fov = 75.0f;
};

// The position and the field of view move in a line. The aim turns the short way round.
[[nodiscard]] inline ShotPose blend_pose(const ShotPose &p_from, const ShotPose &p_to, float p_weight) {
	return {
		Transform3D(p_from.transform.basis.slerp(p_to.transform.basis, p_weight), p_from.transform.origin.lerp(p_to.transform.origin, p_weight)),
		Math::lerp(p_from.fov, p_to.fov, p_weight)
	};
}

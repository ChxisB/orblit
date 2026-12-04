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
[[nodiscard]] inline float blend_progress(float in_elapsed, float in_duration) {
	return in_duration <= 0.0f ? 1.0f : CLAMP(in_elapsed / in_duration, 0.0f, 1.0f);
}
ORBLIT_MSVC_WARNING_POP

// The aim that faces a target, or the current aim when the target is on the camera.
[[nodiscard]] inline Basis look_goal(const Basis &in_current, const Vector3 &in_from, const Vector3 &in_to) {
	const Vector3 direction = in_to - in_from;
	if (direction.length_squared() <= CMP_EPSILON2) {
		return in_current;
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
[[nodiscard]] inline bool outranks(const ShotRank &in_a_arg, const ShotRank &in_b_arg) {
	return in_a_arg.priority != in_b_arg.priority ? in_a_arg.priority > in_b_arg.priority : in_a_arg.stamp > in_b_arg.stamp;
}

// What a camera shows: where it stands, which way it faces and how wide it sees.
struct ShotPose {
	Transform3D transform;
	float fov = 75.0f;
};

// The position and the field of view move in a line. The aim turns the short way round.
[[nodiscard]] inline ShotPose blend_pose(const ShotPose &in_from, const ShotPose &in_to, float in_weight) {
	return {
		Transform3D(in_from.transform.basis.slerp(in_to.transform.basis, in_weight), in_from.transform.origin.lerp(in_to.transform.origin, in_weight)),
		Math::lerp(in_from.fov, in_to.fov, in_weight)
	};
}

/**************************************************************************/
/*  rts_formation.h                                                       */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/span.h"
#include "core/math/math_funcs.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"

enum class RtsFormationShape : uint8_t {
	LINE,
	BLOCK,
	WEDGE,
	RING,
};

struct RtsFormationOptions {
	RtsFormationShape shape = RtsFormationShape::LINE;
	// Distance between neighboring slots in meters. A value below zero or not a number is zero.
	float spacing = 2.0f;
	// The way the formation faces on the ground. Height is ignored. A zero or non finite vector faces -Z.
	Vector3 facing = Vector3(0, 0, -1);
};

// Pure, so a test runs it with no scene. A slot is a spot on the ground. The caller owns the units and decides what a
// slot means.
namespace RtsFormation {

struct Frame {
	Vector3 forward;
	Vector3 right;
};

[[nodiscard]] inline Frame get_frame(const Vector3 &in_facing) {
	Vector3 flat(in_facing.x, 0, in_facing.z);
	const bool usable = flat.is_finite() && flat.length_squared() > CMP_EPSILON2;
	flat = usable ? flat.normalized() : Vector3(0, 0, -1);
	return { flat, flat.cross(Vector3(0, 1, 0)) };
}

// x runs to the right and y runs forward, so rows behind the front have a negative y.
[[nodiscard]] inline Vector2 get_block_slot(int in_index, int in_count, float in_spacing) {
	const int columns = int(Math::ceil(Math::sqrt(float(in_count))));
	const int rows = (in_count + columns - 1) / columns;
	const int row = in_index / columns;
	const int in_row = row == rows - 1 ? in_count - row * columns : columns;
	const float x = (in_index % columns - (in_row - 1) * 0.5f) * in_spacing;
	return Vector2(x, ((rows - 1) * 0.5f - row) * in_spacing);
}

// The tip leads and each rank adds one slot on either side, left first.
[[nodiscard]] inline Vector2 get_wedge_slot(int in_index, int in_count, float in_spacing) {
	const int rank = (in_index + 1) / 2;
	const float side = in_index % 2 == 1 ? -1.0f : 1.0f;
	const float depth_shift = (in_count / 2) * in_spacing * 0.5f;
	return Vector2(side * rank * in_spacing, depth_shift - rank * in_spacing);
}

// Neighbors sit one spacing apart along the chord, so the radius grows with the count.
[[nodiscard]] inline Vector2 get_ring_slot(int in_index, int in_count, float in_spacing) {
	if (in_count == 1) {
		return Vector2();
	}
	const float radius = in_spacing / (2.0f * Math::sin(Math::PI / float(in_count)));
	const float angle = Math::TAU * float(in_index) / float(in_count);
	return Vector2(Math::sin(angle), Math::cos(angle)) * radius;
}

[[nodiscard]] inline Vector2 get_local_slot(RtsFormationShape in_shape, int in_index, int in_count, float in_spacing) {
	switch (in_shape) {
		case RtsFormationShape::BLOCK:
			return get_block_slot(in_index, in_count, in_spacing);
		case RtsFormationShape::WEDGE:
			return get_wedge_slot(in_index, in_count, in_spacing);
		case RtsFormationShape::RING:
			return get_ring_slot(in_index, in_count, in_spacing);
		case RtsFormationShape::LINE:
			break;
	}
	return Vector2((in_index - (in_count - 1) * 0.5f) * in_spacing, 0.0f);
}

// The spots for in_count units around in_center. The first slot is the leading one. Nothing for a count of zero or less.
[[nodiscard]] inline LocalVector<Vector3> get_slots(const Vector3 &in_center, int in_count, const RtsFormationOptions &in_options) {
	LocalVector<Vector3> slots;
	if (in_count <= 0) {
		return slots;
	}
	const Frame frame = get_frame(in_options.facing);
	const float spacing = Math::is_finite(in_options.spacing) ? MAX(in_options.spacing, 0.0f) : 0.0f;
	slots.reserve(in_count);
	for (int i = 0; i < in_count; i++) {
		const Vector2 local = get_local_slot(in_options.shape, i, in_count, spacing);
		slots.push_back(in_center + frame.right * local.x + frame.forward * local.y);
	}
	return slots;
}

struct Ranked {
	real_t across = 0.0f;
	real_t along = 0.0f;
	int index = 0;

	bool operator<(const Ranked &in_other) const {
		if (across != in_other.across) {
			return across < in_other.across;
		}
		return along != in_other.along ? along < in_other.along : index < in_other.index;
	}
};

[[nodiscard]] inline LocalVector<Ranked> rank_points(Span<Vector3> in_points_arg, const Frame &in_frame_arg) {
	LocalVector<Ranked> ranked;
	ranked.reserve(in_points_arg.size());
	for (uint64_t i = 0; i < in_points_arg.size(); i++) {
		ranked.push_back({ in_points_arg[i].dot(in_frame_arg.right), in_points_arg[i].dot(in_frame_arg.forward), int(i) });
	}
	ranked.sort();
	return ranked;
}

// One entry per unit: the index of its slot, or -1 when the slots ran out. Units and slots are both put in order from left
// to right across the facing, then matched in that order, so a line never has two paths that cross.
// shortcut: a deep block can still have two paths cross, upgrade to a least distance match if play shows it.
[[nodiscard]] inline LocalVector<int> get_assignment(Span<Vector3> in_units, Span<Vector3> in_slots, const Vector3 &in_facing) {
	LocalVector<int> assignment;
	assignment.resize(in_units.size());
	for (int &slot : assignment) {
		slot = -1;
	}
	const Frame frame = get_frame(in_facing);
	const LocalVector<Ranked> units = rank_points(in_units, frame);
	const LocalVector<Ranked> slots = rank_points(in_slots, frame);
	const uint32_t matched = MIN(units.size(), slots.size());
	for (uint32_t i = 0; i < matched; i++) {
		assignment[units[i].index] = slots[i].index;
	}
	return assignment;
}

} // namespace RtsFormation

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

[[nodiscard]] inline Frame get_frame(const Vector3 &p_facing) {
	Vector3 flat(p_facing.x, 0, p_facing.z);
	const bool usable = flat.is_finite() && flat.length_squared() > CMP_EPSILON2;
	flat = usable ? flat.normalized() : Vector3(0, 0, -1);
	return { flat, flat.cross(Vector3(0, 1, 0)) };
}

// x runs to the right and y runs forward, so rows behind the front have a negative y.
[[nodiscard]] inline Vector2 get_block_slot(int p_index, int p_count, float p_spacing) {
	const int columns = int(Math::ceil(Math::sqrt(float(p_count))));
	const int rows = (p_count + columns - 1) / columns;
	const int row = p_index / columns;
	const int in_row = row == rows - 1 ? p_count - row * columns : columns;
	const float x = (p_index % columns - (in_row - 1) * 0.5f) * p_spacing;
	return Vector2(x, ((rows - 1) * 0.5f - row) * p_spacing);
}

// The tip leads and each rank adds one slot on either side, left first.
[[nodiscard]] inline Vector2 get_wedge_slot(int p_index, int p_count, float p_spacing) {
	const int rank = (p_index + 1) / 2;
	const float side = p_index % 2 == 1 ? -1.0f : 1.0f;
	const float depth_shift = (p_count / 2) * p_spacing * 0.5f;
	return Vector2(side * rank * p_spacing, depth_shift - rank * p_spacing);
}

// Neighbors sit one spacing apart along the chord, so the radius grows with the count.
[[nodiscard]] inline Vector2 get_ring_slot(int p_index, int p_count, float p_spacing) {
	if (p_count == 1) {
		return Vector2();
	}
	const float radius = p_spacing / (2.0f * Math::sin(Math::PI / float(p_count)));
	const float angle = Math::TAU * float(p_index) / float(p_count);
	return Vector2(Math::sin(angle), Math::cos(angle)) * radius;
}

[[nodiscard]] inline Vector2 get_local_slot(RtsFormationShape p_shape, int p_index, int p_count, float p_spacing) {
	switch (p_shape) {
		case RtsFormationShape::BLOCK:
			return get_block_slot(p_index, p_count, p_spacing);
		case RtsFormationShape::WEDGE:
			return get_wedge_slot(p_index, p_count, p_spacing);
		case RtsFormationShape::RING:
			return get_ring_slot(p_index, p_count, p_spacing);
		case RtsFormationShape::LINE:
			break;
	}
	return Vector2((p_index - (p_count - 1) * 0.5f) * p_spacing, 0.0f);
}

// The spots for p_count units around p_center. The first slot is the leading one. Nothing for a count of zero or less.
[[nodiscard]] inline LocalVector<Vector3> get_slots(const Vector3 &p_center, int p_count, const RtsFormationOptions &p_options) {
	LocalVector<Vector3> slots;
	if (p_count <= 0) {
		return slots;
	}
	const Frame frame = get_frame(p_options.facing);
	const float spacing = Math::is_finite(p_options.spacing) ? MAX(p_options.spacing, 0.0f) : 0.0f;
	slots.reserve(p_count);
	for (int i = 0; i < p_count; i++) {
		const Vector2 local = get_local_slot(p_options.shape, i, p_count, spacing);
		slots.push_back(p_center + frame.right * local.x + frame.forward * local.y);
	}
	return slots;
}

struct Ranked {
	real_t across = 0.0f;
	real_t along = 0.0f;
	int index = 0;

	bool operator<(const Ranked &p_other) const {
		if (across != p_other.across) {
			return across < p_other.across;
		}
		return along != p_other.along ? along < p_other.along : index < p_other.index;
	}
};

[[nodiscard]] inline LocalVector<Ranked> rank_points(Span<Vector3> p_points, const Frame &p_frame) {
	LocalVector<Ranked> ranked;
	ranked.reserve(p_points.size());
	for (uint64_t i = 0; i < p_points.size(); i++) {
		ranked.push_back({ p_points[i].dot(p_frame.right), p_points[i].dot(p_frame.forward), int(i) });
	}
	ranked.sort();
	return ranked;
}

// One entry per unit: the index of its slot, or -1 when the slots ran out. Units and slots are both put in order from left
// to right across the facing, then matched in that order, so a line never has two paths that cross.
// shortcut: a deep block can still have two paths cross, upgrade to a least distance match if play shows it.
[[nodiscard]] inline LocalVector<int> get_assignment(Span<Vector3> p_units, Span<Vector3> p_slots, const Vector3 &p_facing) {
	LocalVector<int> assignment;
	assignment.resize(p_units.size());
	for (int &slot : assignment) {
		slot = -1;
	}
	const Frame frame = get_frame(p_facing);
	const LocalVector<Ranked> units = rank_points(p_units, frame);
	const LocalVector<Ranked> slots = rank_points(p_slots, frame);
	const uint32_t matched = MIN(units.size(), slots.size());
	for (uint32_t i = 0; i < matched; i++) {
		assignment[units[i].index] = slots[i].index;
	}
	return assignment;
}

} // namespace RtsFormation

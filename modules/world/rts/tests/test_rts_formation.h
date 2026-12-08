/**************************************************************************/
/*  test_rts_formation.h                                                  */

#pragma once

#include "../rts_formation.h"

#include "tests/test_macros.h"

namespace TestRtsFormation {

static RtsFormationOptions options(RtsFormationShape in_shape, const Vector3 &in_facing = Vector3(0, 0, -1), float in_spacing = 2.0f) {
	RtsFormationOptions result;
	result.shape = in_shape;
	result.facing = in_facing;
	result.spacing = in_spacing;
	return result;
}

static Vector3 centroid(const LocalVector<Vector3> &in_slots) {
	Vector3 sum;
	for (const Vector3 &slot : in_slots) {
		sum += slot;
	}
	return sum / float(in_slots.size());
}

static int count_distinct(const Vector<float> &in_values_arg) {
	Vector<float> seen;
	for (const float value : in_values_arg) {
		bool known = false;
		for (const float other : seen) {
			known = known || Math::abs(value - other) < 0.01f;
		}
		if (!known) {
			seen.push_back(value);
		}
	}
	return seen.size();
}

static float side_of(const Vector3 &in_a_arg, const Vector3 &in_b_arg, const Vector3 &in_c) {
	return (in_b_arg.x - in_a_arg.x) * (in_c.z - in_a_arg.z) - (in_b_arg.z - in_a_arg.z) * (in_c.x - in_a_arg.x);
}

static bool paths_cross(const Vector3 &in_a_arg, const Vector3 &in_b_arg, const Vector3 &in_c, const Vector3 &in_d) {
	return side_of(in_a_arg, in_b_arg, in_c) * side_of(in_a_arg, in_b_arg, in_d) < 0 && side_of(in_c, in_d, in_a_arg) * side_of(in_c, in_d, in_b_arg) < 0;
}

TEST_CASE("[RtsFormation] A line of five is centered on the point and square to the facing") {
	const Vector3 center(10, 0, 5);
	const Vector3 facing(1, 0, 0);
	const LocalVector<Vector3> slots = RtsFormation::get_slots(center, 5, options(RtsFormationShape::LINE, facing));
	REQUIRE_EQ(slots.size(), 5u);
	CHECK((centroid(slots) - center).length() < 0.001f);
	for (const Vector3 &slot : slots) {
		CHECK(Math::abs((slot - center).dot(facing)) < 0.001f);
	}
	for (uint32_t i = 1; i < slots.size(); i++) {
		CHECK(Math::is_equal_approx((slots[i] - slots[i - 1]).length(), real_t(2)));
	}
}

TEST_CASE("[RtsFormation] A block is as square as the count allows") {
	for (const int count : { 4, 9, 10, 7 }) {
		const LocalVector<Vector3> slots = RtsFormation::get_slots(Vector3(), count, options(RtsFormationShape::BLOCK));
		Vector<float> across;
		Vector<float> along;
		for (const Vector3 &slot : slots) {
			across.push_back(slot.x);
			along.push_back(slot.z);
		}
		const int columns = count_distinct(across);
		const int rows = count_distinct(along);
		CHECK_MESSAGE(Math::abs(columns - rows) <= 1, "count ", count);
		CHECK_MESSAGE(columns * rows >= count, "count ", count);
		// Every row is centered across, but a short last row pulls the middle toward the front.
		const Vector3 middle = centroid(slots);
		CHECK_MESSAGE(Math::abs(middle.x) < 0.001f, "count ", count);
		const bool full = columns * rows == count;
		const bool level = !full || Math::abs(middle.z) < 0.001f;
		CHECK_MESSAGE(level, "count ", count);
	}
}

TEST_CASE("[RtsFormation] A ring has even spacing and one radius") {
	const Vector3 center(3, 0, -4);
	const LocalVector<Vector3> slots = RtsFormation::get_slots(center, 8, options(RtsFormationShape::RING, Vector3(0, 0, -1), 3.0f));
	REQUIRE_EQ(slots.size(), 8u);
	const real_t radius = (slots[0] - center).length();
	for (uint32_t i = 0; i < slots.size(); i++) {
		CHECK(Math::is_equal_approx((slots[i] - center).length(), radius));
		CHECK(Math::is_equal_approx((slots[i] - slots[(i + 1) % slots.size()]).length(), real_t(3)));
	}
}

TEST_CASE("[RtsFormation] A wedge leads with its tip and is level across the facing") {
	const LocalVector<Vector3> slots = RtsFormation::get_slots(Vector3(), 5, options(RtsFormationShape::WEDGE));
	REQUIRE_EQ(slots.size(), 5u);
	for (uint32_t i = 1; i < slots.size(); i++) {
		// Forward is -Z, so a slot further forward has a smaller z.
		CHECK(slots[0].z < slots[i].z);
	}
	CHECK(Math::abs(centroid(slots).x) < 0.001f);
	CHECK(Math::is_equal_approx(slots[1].x, -slots[2].x));
	CHECK(Math::is_equal_approx(slots[1].z, slots[2].z));
}

TEST_CASE("[RtsFormation] One unit gets the point and none gets nothing") {
	const Vector3 center(7, 1, -2);
	for (const RtsFormationShape shape : { RtsFormationShape::LINE, RtsFormationShape::BLOCK, RtsFormationShape::WEDGE, RtsFormationShape::RING }) {
		const LocalVector<Vector3> one = RtsFormation::get_slots(center, 1, options(shape));
		REQUIRE_EQ(one.size(), 1u);
		CHECK((one[0] - center).length() < 0.001f);
		CHECK(RtsFormation::get_slots(center, 0, options(shape)).is_empty());
		CHECK(RtsFormation::get_slots(center, -3, options(shape)).is_empty());
	}
}

TEST_CASE("[RtsFormation] Bad options fall back to safe values") {
	const LocalVector<Vector3> flat = RtsFormation::get_slots(Vector3(), 3, options(RtsFormationShape::LINE, Vector3(0, 5, -1)));
	const LocalVector<Vector3> level = RtsFormation::get_slots(Vector3(), 3, options(RtsFormationShape::LINE, Vector3(0, 0, -1)));
	for (uint32_t i = 0; i < 3; i++) {
		CHECK((flat[i] - level[i]).length() < 0.001f);
	}
	for (const Vector3 &facing : { Vector3(), Vector3(Math::NaN, 0, 1), Vector3(0, 1, 0) }) {
		const LocalVector<Vector3> slots = RtsFormation::get_slots(Vector3(), 3, options(RtsFormationShape::LINE, facing));
		CHECK((slots[0] - level[0]).length() < 0.001f);
	}
	for (const float spacing : { -2.0f, float(Math::NaN) }) {
		const LocalVector<Vector3> packed = RtsFormation::get_slots(Vector3(1, 0, 1), 4, options(RtsFormationShape::LINE, Vector3(0, 0, -1), spacing));
		for (const Vector3 &slot : packed) {
			CHECK((slot - Vector3(1, 0, 1)).length() < 0.001f);
		}
	}
}

TEST_CASE("[RtsFormation] Assignment gives every unit its own slot") {
	const Vector3 units_data[] = { Vector3(0, 0, 10), Vector3(0, 0, 10), Vector3(1, 0, 9), Vector3(-2, 0, 11) };
	const LocalVector<Vector3> units(Span<Vector3>(units_data, 4));
	const LocalVector<Vector3> slots = RtsFormation::get_slots(Vector3(), 4, options(RtsFormationShape::BLOCK));
	const LocalVector<int> assignment = RtsFormation::get_assignment(units, slots, Vector3(0, 0, -1));
	REQUIRE_EQ(assignment.size(), 4u);
	bool used[4] = { false, false, false, false };
	for (const int slot : assignment) {
		REQUIRE(slot >= 0);
		REQUIRE(slot < 4);
		CHECK_FALSE(used[slot]);
		used[slot] = true;
	}
}

TEST_CASE("[RtsFormation] Assignment never crosses two paths on a line") {
	const Vector3 units_data[] = { Vector3(2.2f, 0, 8), Vector3(-3.1f, 0, 9), Vector3(5.0f, 0, 10), Vector3(-1.2f, 0, 11), Vector3(0.4f, 0, 12) };
	const Vector3 facings[] = { Vector3(0, 0, -1), Vector3(0, 0, 1) };
	for (const Vector3 &facing : facings) {
		const LocalVector<Vector3> units(Span<Vector3>(units_data, 5));
		const LocalVector<Vector3> slots = RtsFormation::get_slots(Vector3(), 5, options(RtsFormationShape::LINE, facing));
		const LocalVector<int> assignment = RtsFormation::get_assignment(units, slots, facing);
		for (uint32_t a = 0; a < units.size(); a++) {
			for (uint32_t b = a + 1; b < units.size(); b++) {
				CHECK_FALSE(paths_cross(units[a], slots[assignment[a]], units[b], slots[assignment[b]]));
			}
		}
	}
}

TEST_CASE("[RtsFormation] Assignment follows the facing") {
	// Facing +X puts the line along Z, so the unit with the smallest z takes the first slot across.
	const Vector3 units_data[] = { Vector3(-10, 0, 4), Vector3(-10, 0, -4), Vector3(-10, 0, 0) };
	const Vector3 facing(1, 0, 0);
	const LocalVector<Vector3> units(Span<Vector3>(units_data, 3));
	const LocalVector<Vector3> slots = RtsFormation::get_slots(Vector3(), 3, options(RtsFormationShape::LINE, facing));
	const LocalVector<int> assignment = RtsFormation::get_assignment(units, slots, facing);
	CHECK(Math::is_equal_approx(slots[assignment[0]].z, real_t(2)));
	CHECK(Math::is_equal_approx(slots[assignment[1]].z, real_t(-2)));
	CHECK(Math::abs(slots[assignment[2]].z) < 0.001f);
}

TEST_CASE("[RtsFormation] Assignment marks units that found no slot") {
	const Vector3 units_data[] = { Vector3(0, 0, 5), Vector3(3, 0, 5), Vector3(6, 0, 5) };
	const LocalVector<Vector3> units(Span<Vector3>(units_data, 3));
	const LocalVector<Vector3> two = RtsFormation::get_slots(Vector3(), 2, options(RtsFormationShape::LINE));
	const LocalVector<int> short_of_slots = RtsFormation::get_assignment(units, two, Vector3(0, 0, -1));
	REQUIRE_EQ(short_of_slots.size(), 3u);
	int unplaced = 0;
	for (const int slot : short_of_slots) {
		unplaced += slot < 0 ? 1 : 0;
	}
	CHECK_EQ(unplaced, 1);
	const LocalVector<int> none = RtsFormation::get_assignment(units, LocalVector<Vector3>(), Vector3(0, 0, -1));
	for (const int slot : none) {
		CHECK_EQ(slot, -1);
	}
	CHECK(RtsFormation::get_assignment(LocalVector<Vector3>(), two, Vector3(0, 0, -1)).is_empty());
}

} // namespace TestRtsFormation

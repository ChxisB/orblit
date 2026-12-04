/**************************************************************************/
/*  test_vector3i.cpp                                                     */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_vector3i)

#include "core/math/vector3i.h"

namespace TestVector3i {

void expect_vector(const Vector3i &in_actual, const Vector3i &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual == in_expected, vformat("%s: got %s, expected %s.", in_label, String(in_actual), String(in_expected)));
}

TEST_CASE("[Vector3i] The default vector is zero") {
	constexpr Vector3i empty;
	constexpr Vector3i zero(0, 0, 0);

	static_assert(empty == zero, "The default constructor must give the zero vector.");
}

TEST_CASE("[Vector3i] Largest and smallest axis") {
	Vector3i vector(1, 2, 3);

	CHECK(vector.max_axis_index() == Vector3i::Axis::AXIS_Z);
	CHECK(vector.min_axis_index() == Vector3i::Axis::AXIS_X);
	CHECK(vector[vector.max_axis_index()] == 3);
	CHECK(vector[vector.min_axis_index()] == 1);

	vector[Vector3i::Axis::AXIS_Y] = 5;
	CHECK_MESSAGE(vector[Vector3i::Axis::AXIS_Y] == 5, "Writing through the index operator must change the component.");
}

TEST_CASE("[Vector3i] Clamping into a range") {
	constexpr Vector3i ten(10, 10, 10);

	expect_vector(Vector3i(-5, 5, 15).clamp(Vector3i(), ten), Vector3i(0, 5, 10), "clamp into 0 to 10");
	expect_vector(ten.clamp(Vector3i(0, 10, 15), Vector3i(5, 10, 20)), Vector3i(5, 10, 15), "clamp into mixed ranges");
}

TEST_CASE("[Vector3i] Length and distance") {
	struct Row {
		Vector3i vector;
		int length_squared;
		double length;
	};

	// The squared length stays an exact integer. Only the root needs a tolerance.
	const Row rows[] = {
		{ Vector3i(10, 10, 10), 300, 10 * Math::SQRT3 },
		{ Vector3i(20, 30, 40), 2900, 53.8516481 },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(row.vector.length_squared() == row.length_squared, vformat("Squared length of %s.", String(row.vector)));
		CHECK_MESSAGE(row.vector.length() == doctest::Approx(row.length), vformat("Length of %s.", String(row.vector)));
	}

	constexpr Vector3i from(10, 10, 10);
	constexpr Vector3i to(20, 30, 40);
	CHECK(from.distance_squared_to(to) == 1400);
	CHECK(from.distance_to(to) == doctest::Approx(37.4165739));
}

TEST_CASE("[Vector3i] Arithmetic operators") {
	constexpr Vector3i a(4, 5, 9);
	constexpr Vector3i b(1, 2, 3);

	static_assert(a + b == Vector3i(5, 7, 12), "Addition works per component.");
	static_assert(a - b == Vector3i(3, 3, 6), "Subtraction works per component.");
	static_assert(a * b == Vector3i(4, 10, 27), "Multiplication works per component.");
	static_assert(a / b == Vector3i(4, 2, 3), "Division works per component and drops the remainder.");
	static_assert(a * 2 == Vector3i(8, 10, 18), "Scaling multiplies every component.");
	static_assert(a / 2 == Vector3i(2, 2, 4), "Scaling divides every component.");
}

TEST_CASE("[Vector3i] Conversion to and from Vector3") {
	constexpr Vector3i a(4, 5, 9);
	constexpr Vector3i b(1, 2, 3);

	CHECK((Vector3)a == Vector3(4, 5, 9));
	CHECK((Vector3)b == Vector3(1, 2, 3));
	// Converting from floats cuts off the fraction instead of rounding.
	expect_vector(Vector3i(Vector3(1.1, 2.9, 3.9)), Vector3i(1, 2, 3), "from Vector3");
}

TEST_CASE("[Vector3i] Component wise minimum, maximum and snapping") {
	constexpr Vector3i vector(1, 3, -7);

	expect_vector(vector.min(Vector3i(3, 2, 5)), Vector3i(1, 2, -7), "min");
	expect_vector(vector.max(Vector3i(5, 2, 4)), Vector3i(5, 3, 4), "max");
	expect_vector(vector.snapped(Vector3i(4, 2, 5)), Vector3i(0, 4, -5), "snapped");
}

TEST_CASE("[Vector3i] Absolute value and sign") {
	constexpr Vector3i positive(1, 3, 5);
	constexpr Vector3i mixed(1, -3, -5);

	expect_vector(positive.abs(), positive, "abs of a positive vector");
	expect_vector(mixed.abs(), positive, "abs of a mixed vector");
	expect_vector(positive.sign(), Vector3i(1, 1, 1), "sign of a positive vector");
	expect_vector(mixed.sign(), Vector3i(1, -1, -1), "sign of a mixed vector");
}

TEST_CASE("[Vector3i] Dividing the smallest integer by minus one") {
	// INT32_MIN / -1 overflows the quotient. That is undefined behavior, and on x86 it traps in hardware.
	// The vector operators must wrap the quotient and report a zero remainder instead.
	const Vector3i smallest(INT32_MIN, 0, 0);
	const Vector3i minus_one(-1, 1, 1);
	const Vector3i zero;

	expect_vector(smallest / minus_one, smallest, "vector division wraps");
	expect_vector(smallest / -1, smallest, "scalar division wraps");
	expect_vector(smallest % minus_one, zero, "vector modulo is zero");
	expect_vector(smallest % -1, zero, "scalar modulo is zero");

	Vector3i assigned = smallest;
	assigned /= -1;
	expect_vector(assigned, smallest, "division assignment wraps");
	assigned = smallest;
	assigned %= -1;
	expect_vector(assigned, zero, "modulo assignment is zero");

	// A quotient that fits must keep its ordinary result.
	const Vector3i ordinary(10, -20, 30);
	expect_vector(ordinary / -1, Vector3i(-10, 20, -30), "ordinary division by -1");
	expect_vector(ordinary % -1, zero, "ordinary modulo by -1");
}

} // namespace TestVector3i

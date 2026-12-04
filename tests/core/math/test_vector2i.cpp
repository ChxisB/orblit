/**************************************************************************/
/*  test_vector2i.cpp                                                     */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_vector2i)

#include "core/math/vector2.h"
#include "core/math/vector2i.h"

namespace TestVector2i {

void expect_vector(const Vector2i &in_actual, const Vector2i &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual == in_expected, vformat("%s: got %s, expected %s.", in_label, String(in_actual), String(in_expected)));
}

TEST_CASE("[Vector2i] The default vector is zero") {
	constexpr Vector2i empty;
	constexpr Vector2i zero(0, 0);

	static_assert(empty == zero, "The default constructor must give the zero vector.");
}

TEST_CASE("[Vector2i] Largest and smallest axis") {
	Vector2i vector(2, 3);

	CHECK(vector.max_axis_index() == Vector2i::Axis::AXIS_Y);
	CHECK(vector.min_axis_index() == Vector2i::Axis::AXIS_X);
	CHECK(vector[vector.min_axis_index()] == 2);

	vector[Vector2i::Axis::AXIS_Y] = 5;
	CHECK_MESSAGE(vector[Vector2i::Axis::AXIS_Y] == 5, "Writing through the index operator must change the component.");
}

TEST_CASE("[Vector2i] Clamping into a range") {
	constexpr Vector2i ten(10, 10);

	expect_vector(Vector2i(-5, 15).clamp(Vector2i(), ten), Vector2i(0, 10), "clamp into 0 to 10");
	expect_vector(ten.clamp(Vector2i(0, 15), Vector2i(5, 20)), Vector2i(5, 15), "clamp into mixed ranges");
}

TEST_CASE("[Vector2i] Length and distance") {
	struct Row {
		Vector2i vector;
		int length_squared;
		double length;
	};

	// The squared length stays an exact integer. Only the root needs a tolerance.
	const Row rows[] = {
		{ Vector2i(10, 10), 200, 10 * Math::SQRT2 },
		{ Vector2i(20, 30), 1300, 36.0555128 },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(row.vector.length_squared() == row.length_squared, vformat("Squared length of %s.", String(row.vector)));
		CHECK_MESSAGE(row.vector.length() == doctest::Approx(row.length), vformat("Length of %s.", String(row.vector)));
	}

	constexpr Vector2i from(10, 10);
	constexpr Vector2i to(20, 30);
	CHECK(from.distance_squared_to(to) == 500);
	CHECK(from.distance_to(to) == doctest::Approx(22.3606798));
}

TEST_CASE("[Vector2i] Arithmetic operators") {
	constexpr Vector2i a(5, 9);
	constexpr Vector2i b(2, 3);

	static_assert(a + b == Vector2i(7, 12), "Addition works per component.");
	static_assert(a - b == Vector2i(3, 6), "Subtraction works per component.");
	static_assert(a * b == Vector2i(10, 27), "Multiplication works per component.");
	static_assert(a / b == Vector2i(2, 3), "Division works per component and drops the remainder.");
	static_assert(a * 2 == Vector2i(10, 18), "Scaling multiplies every component.");
	static_assert(a / 2 == Vector2i(2, 4), "Scaling divides every component.");
}

TEST_CASE("[Vector2i] Conversion to and from Vector2") {
	constexpr Vector2i a(5, 9);
	constexpr Vector2i b(2, 3);

	CHECK((Vector2)a == Vector2(5, 9));
	CHECK((Vector2)b == Vector2(2, 3));
	// Converting from floats cuts off the fraction instead of rounding.
	expect_vector(Vector2i(Vector2(1.1, 2.9)), Vector2i(1, 2), "from Vector2");
}

TEST_CASE("[Vector2i] Aspect ratio, minimum, maximum and snapping") {
	constexpr Vector2i vector(1, 3);

	CHECK(vector.aspect() == doctest::Approx((real_t)1.0 / (real_t)3.0));
	expect_vector(vector.min(Vector2i(3, 2)), Vector2i(1, 2), "min");
	expect_vector(vector.max(Vector2i(5, 2)), Vector2i(5, 3), "max");
	expect_vector(vector.snapped(Vector2i(4, 2)), Vector2i(0, 4), "snapped");
}

TEST_CASE("[Vector2i] Absolute value and sign") {
	constexpr Vector2i positive(1, 3);
	constexpr Vector2i mixed(1, -3);

	expect_vector(positive.abs(), positive, "abs of a positive vector");
	expect_vector(mixed.abs(), positive, "abs of a mixed vector");
	expect_vector(positive.sign(), Vector2i(1, 1), "sign of a positive vector");
	expect_vector(mixed.sign(), Vector2i(1, -1), "sign of a mixed vector");
}

TEST_CASE("[Vector2i] Dividing the smallest integer by minus one") {
	// INT32_MIN / -1 overflows the quotient. That is undefined behavior, and on x86 it traps in hardware.
	// The vector operators must wrap the quotient and report a zero remainder instead.
	const Vector2i smallest(INT32_MIN, 0);
	const Vector2i minus_one(-1, 1);
	const Vector2i zero;

	expect_vector(smallest / minus_one, smallest, "vector division wraps");
	expect_vector(smallest / -1, smallest, "scalar division wraps");
	expect_vector(smallest % minus_one, zero, "vector modulo is zero");
	expect_vector(smallest % -1, zero, "scalar modulo is zero");

	Vector2i assigned = smallest;
	assigned /= -1;
	expect_vector(assigned, smallest, "division assignment wraps");
	assigned = smallest;
	assigned %= -1;
	expect_vector(assigned, zero, "modulo assignment is zero");

	// A quotient that fits must keep its ordinary result.
	const Vector2i ordinary(10, -20);
	expect_vector(ordinary / -1, Vector2i(-10, 20), "ordinary division by -1");
	expect_vector(ordinary % -1, zero, "ordinary modulo by -1");
}

} // namespace TestVector2i

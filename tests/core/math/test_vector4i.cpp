/**************************************************************************/
/*  test_vector4i.cpp                                                     */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_vector4i)

#include "core/math/vector4i.h"

namespace TestVector4i {

void expect_vector(const Vector4i &in_actual, const Vector4i &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual == in_expected, vformat("%s: got %s, expected %s.", in_label, String(in_actual), String(in_expected)));
}

TEST_CASE("[Vector4i] The default vector is zero") {
	constexpr Vector4i empty;
	constexpr Vector4i zero(0, 0, 0, 0);

	static_assert(empty == zero, "The default constructor must give the zero vector.");
}

TEST_CASE("[Vector4i] Largest and smallest axis") {
	Vector4i vector(1, 2, 3, 4);

	CHECK(vector.max_axis_index() == Vector4i::Axis::AXIS_W);
	CHECK(vector.min_axis_index() == Vector4i::Axis::AXIS_X);
	CHECK(vector[vector.max_axis_index()] == 4);
	CHECK(vector[vector.min_axis_index()] == 1);

	vector[Vector4i::Axis::AXIS_Y] = 5;
	CHECK_MESSAGE(vector[Vector4i::Axis::AXIS_Y] == 5, "Writing through the index operator must change the component.");
}

TEST_CASE("[Vector4i] Clamping into a range") {
	constexpr Vector4i ten(10, 10, 10, 10);

	expect_vector(Vector4i(-5, 5, 15, INT_MAX).clamp(Vector4i(), ten), Vector4i(0, 5, 10, 10), "clamp into 0 to 10");
	expect_vector(ten.clamp(Vector4i(0, 10, 15, -10), Vector4i(5, 10, 20, -5)), Vector4i(5, 10, 15, -5), "clamp into mixed ranges");
}

TEST_CASE("[Vector4i] Length and distance") {
	struct Row {
		Vector4i vector;
		int length_squared;
		double length;
	};

	// The squared length stays an exact integer. Only the root needs a tolerance.
	const Row rows[] = {
		{ Vector4i(10, 10, 10, 10), 400, 20 },
		{ Vector4i(20, 30, 40, 50), 5400, 73.4846923 },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(row.vector.length_squared() == row.length_squared, vformat("Squared length of %s.", String(row.vector)));
		CHECK_MESSAGE(row.vector.length() == doctest::Approx(row.length), vformat("Length of %s.", String(row.vector)));
	}

	constexpr Vector4i from(10, 10, 10, 10);
	constexpr Vector4i to(20, 30, 40, 50);
	CHECK(from.distance_squared_to(to) == 3000);
	CHECK(from.distance_to(to) == doctest::Approx(54.7722558));
}

TEST_CASE("[Vector4i] Arithmetic operators") {
	constexpr Vector4i a(4, 5, 9, 2);
	constexpr Vector4i b(1, 2, 3, 4);

	static_assert(-a == Vector4i(-4, -5, -9, -2), "Negation flips every sign.");
	static_assert(a + b == Vector4i(5, 7, 12, 6), "Addition works per component.");
	static_assert(a - b == Vector4i(3, 3, 6, -2), "Subtraction works per component.");
	static_assert(a * b == Vector4i(4, 10, 27, 8), "Multiplication works per component.");
	// Integer division drops the remainder, so 2 / 4 is 0.
	static_assert(a / b == Vector4i(4, 2, 3, 0), "Division works per component.");
	static_assert(a * 2 == Vector4i(8, 10, 18, 4), "Scaling multiplies every component.");
	static_assert(a / 2 == Vector4i(2, 2, 4, 1), "Scaling divides every component.");
}

TEST_CASE("[Vector4i] Conversion to and from Vector4") {
	constexpr Vector4i a(4, 5, 9, 2);
	constexpr Vector4i b(1, 2, 3, 4);

	CHECK((Vector4)a == Vector4(4, 5, 9, 2));
	CHECK((Vector4)b == Vector4(1, 2, 3, 4));
	// Converting from floats cuts off the fraction instead of rounding.
	expect_vector(Vector4i(Vector4(1.1, 2.9, 3.9, 100.5)), Vector4i(1, 2, 3, 100), "from Vector4");
}

TEST_CASE("[Vector4i] Component wise minimum, maximum and snapping") {
	constexpr Vector4i vector(1, 3, -7, 13);

	expect_vector(vector.min(Vector4i(3, 2, 5, 8)), Vector4i(1, 2, -7, 8), "min");
	expect_vector(vector.max(Vector4i(5, 2, 4, 8)), Vector4i(5, 3, 4, 13), "max");
	expect_vector(vector.snapped(Vector4i(4, 2, 5, 8)), Vector4i(0, 4, -5, 16), "snapped");
}

TEST_CASE("[Vector4i] Absolute value and sign") {
	constexpr Vector4i positive(1, 3, 5, 7);
	constexpr Vector4i mixed(1, -3, -5, 7);

	expect_vector(positive.abs(), positive, "abs of a positive vector");
	expect_vector(mixed.abs(), positive, "abs of a mixed vector");
	expect_vector(positive.sign(), Vector4i(1, 1, 1, 1), "sign of a positive vector");
	expect_vector(mixed.sign(), Vector4i(1, -1, -1, 1), "sign of a mixed vector");
}

TEST_CASE("[Vector4i] Dividing the smallest integer by minus one") {
	// INT32_MIN / -1 overflows the quotient. That is undefined behavior, and on x86 it traps in hardware.
	// The vector operators must wrap the quotient and report a zero remainder instead.
	const Vector4i smallest(INT32_MIN, 0, 0, 0);
	const Vector4i minus_one(-1, 1, 1, 1);
	const Vector4i zero;

	expect_vector(smallest / minus_one, smallest, "vector division wraps");
	expect_vector(smallest / -1, smallest, "scalar division wraps");
	expect_vector(smallest % minus_one, zero, "vector modulo is zero");
	expect_vector(smallest % -1, zero, "scalar modulo is zero");

	Vector4i assigned = smallest;
	assigned /= -1;
	expect_vector(assigned, smallest, "division assignment wraps");
	assigned = smallest;
	assigned %= -1;
	expect_vector(assigned, zero, "modulo assignment is zero");

	// A quotient that fits must keep its ordinary result.
	const Vector4i ordinary(10, -20, 30, -40);
	expect_vector(ordinary / -1, Vector4i(-10, 20, -30, 40), "ordinary division by -1");
	expect_vector(ordinary % -1, zero, "ordinary modulo by -1");
}

} // namespace TestVector4i

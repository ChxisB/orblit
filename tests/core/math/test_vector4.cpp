/**************************************************************************/
/*  test_vector4.cpp                                                      */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_vector4)

#include "core/math/vector4.h"

namespace TestVector4 {

// The helpers print both vectors when a check fails, so a failure shows the numbers and not only the label.
void expect_exact(const Vector4 &in_actual, const Vector4 &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual == in_expected, vformat("%s: got %s, expected %s", in_label, String(in_actual), String(in_expected)));
}

void expect_near(const Vector4 &in_actual, const Vector4 &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual.is_equal_approx(in_expected), vformat("%s: got %s, expected %s", in_label, String(in_actual), String(in_expected)));
}

void expect_scalar_near(real_t in_actual, real_t in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual == doctest::Approx(in_expected), vformat("%s: got %s, expected %s", in_label, in_actual, in_expected));
}

TEST_CASE("[Vector4] A default vector is zero") {
	static_assert(Vector4() == Vector4(0.0, 0.0, 0.0, 0.0), "A default constructed Vector4 must be zero.");
}

TEST_CASE("[Vector4] Largest and smallest axis") {
	Vector4 vector(1.2, 3.4, 5.6, -0.9);
	CHECK(vector.max_axis_index() == Vector4::Axis::AXIS_Z);
	CHECK(vector.min_axis_index() == Vector4::Axis::AXIS_W);
	CHECK(vector[vector.max_axis_index()] == (real_t)5.6);
	CHECK(vector[vector.min_axis_index()] == (real_t)-0.9);

	vector[Vector4::Axis::AXIS_Y] = 3.7;
	CHECK(vector[Vector4::Axis::AXIS_Y] == (real_t)3.7);
}

TEST_CASE("[Vector4] Interpolation") {
	constexpr Vector4 from(1, 2, 3, 4);
	constexpr Vector4 to(4, 5, 6, 7);
	constexpr Vector4 before(0, 0, 0, 0);
	constexpr Vector4 after(7, 7, 7, 7);

	expect_exact(from.lerp(to, 0.5), Vector4(2.5, 3.5, 4.5, 5.5), "lerp halfway");
	expect_near(from.lerp(to, 1.0 / 3.0), Vector4(2, 3, 4, 5), "lerp a third");
	expect_exact(from.cubic_interpolate(to, before, after, 0.5), Vector4(2.375, 3.5, 4.625, 5.75), "cubic interpolation halfway");
	expect_near(from.cubic_interpolate(to, before, after, 1.0 / 3.0), Vector4(1.8518519, 2.9629631, 4.0740743, 5.1851852), "cubic interpolation a third");
}

TEST_CASE("[Vector4] Length and distance") {
	constexpr Vector4 tens(10, 10, 10, 10);
	constexpr Vector4 other(20, 30, 40, 50);

	CHECK(tens.length_squared() == 400);
	expect_scalar_near(tens.length(), 20, "length of the tens vector");
	CHECK(other.length_squared() == 5400);
	expect_scalar_near(other.length(), 73.4846923, "length of the other vector");
	expect_scalar_near(tens.distance_to(other), 54.7722558, "distance between the vectors");
	expect_scalar_near(tens.distance_squared_to(other), 3000, "squared distance between the vectors");
}

TEST_CASE("[Vector4] Clamping") {
	constexpr Vector4 tens(10, 10, 10, 10);

	expect_exact(Vector4(-5, 5, 15, -15).clamp(Vector4(), tens), Vector4(0, 5, 10, 0), "clamp into a box");
	expect_exact(tens.clamp(Vector4(0, 10, 15, 18), Vector4(5, 10, 20, 25)), Vector4(5, 10, 15, 18), "clamp where the vector is outside on three axes");
}

TEST_CASE("[Vector4] Normalizing") {
	CHECK(Vector4(1, 0, 0, 0).is_normalized());
	CHECK_FALSE(Vector4(1, 1, 1, 1).is_normalized());

	expect_exact(Vector4(1, 0, 0, 0).normalized(), Vector4(1, 0, 0, 0), "a unit vector stays as it is");
	expect_near(Vector4(1, 1, 0, 0).normalized(), Vector4(Math::SQRT12, Math::SQRT12, 0, 0), "normalize a flat diagonal");
	expect_near(Vector4(1, 1, 1, 1).normalized(), Vector4(0.5, 0.5, 0.5, 0.5), "normalize the hypercube diagonal");
}

TEST_CASE("[Vector4] Arithmetic operators") {
	constexpr Vector4 decimal_a(2.3, 4.9, 7.8, 3.2);
	constexpr Vector4 decimal_b(1.2, 3.4, 5.6, 1.7);
	expect_near(decimal_a + decimal_b, Vector4(3.5, 8.3, 13.4, 4.9), "sum of decimals");
	expect_near(decimal_a - decimal_b, Vector4(1.1, 1.5, 2.2, 1.5), "difference of decimals");
	expect_near(decimal_a * decimal_b, Vector4(2.76, 16.66, 43.68, 5.44), "product of decimals");
	expect_near(decimal_a / decimal_b, Vector4(1.9166667, 1.4411765, 1.3928571, 1.8823529), "quotient of decimals");
	expect_near(decimal_a * 2, Vector4(4.6, 9.8, 15.6, 6.4), "decimals times a scalar");
	expect_near(decimal_a / 2, Vector4(1.15, 2.45, 3.9, 1.6), "decimals over a scalar");
	static_assert(-decimal_a == Vector4(-2.3, -4.9, -7.8, -3.2), "Negation flips every sign.");

	// Powers of two and small integers are exact in binary, so these are checked at compile time without a tolerance.
	constexpr Vector4 power_a(0.75, 1.5, 0.625, 0.125);
	constexpr Vector4 power_b(0.5, 0.125, 0.25, 0.75);
	static_assert(power_a + power_b == Vector4(1.25, 1.625, 0.875, 0.875), "Adding powers of two is exact.");
	static_assert(power_a - power_b == Vector4(0.25, 1.375, 0.375, -0.625), "Subtracting powers of two is exact.");
	static_assert(power_a * power_b == Vector4(0.375, 0.1875, 0.15625, 0.09375), "Multiplying powers of two is exact.");
	static_assert(power_a / power_b == Vector4(1.5, 12.0, 2.5, 1.0 / 6.0), "Dividing powers of two is exact.");
	static_assert(power_a * 2 == Vector4(1.5, 3, 1.25, 0.25), "Scaling powers of two is exact.");
	static_assert(power_a / 2 == Vector4(0.375, 0.75, 0.3125, 0.0625), "Halving powers of two is exact.");

	constexpr Vector4 whole_a(4, 5, 9, 2);
	constexpr Vector4 whole_b(1, 2, 3, 1);
	static_assert(whole_a + whole_b == Vector4(5, 7, 12, 3), "Adding integers is exact.");
	static_assert(whole_a - whole_b == Vector4(3, 3, 6, 1), "Subtracting integers is exact.");
	static_assert(whole_a * whole_b == Vector4(4, 10, 27, 2), "Multiplying integers is exact.");
	static_assert(whole_a / whole_b == Vector4(4, 2.5, 3, 2), "Dividing integers is exact.");
	static_assert(whole_a * 2 == Vector4(8, 10, 18, 4), "Scaling integers is exact.");
	static_assert(whole_a / 2 == Vector4(2, 2.5, 4.5, 1), "Halving integers is exact.");
}

TEST_CASE("[Vector4] Conversion to text") {
	CHECK((String)Vector4(2.3, 4.9, 7.8, 3.2) == "(2.3, 4.9, 7.8, 3.2)");
	CHECK((String)Vector4(1.2, 3.4, 5.6, 1.7) == "(1.2, 3.4, 5.6, 1.7)");
	CHECK((String)Vector4(9.7, 9.8, 9.9, -1.8) == "(9.7, 9.8, 9.9, -1.8)");

	// The text carries as many digits as the real type can hold.
#ifdef REAL_T_IS_DOUBLE
	constexpr const char *constants_text = "(2.71828182845905, 1.4142135623731, 1.73205080756888, 1.73205080756888)";
#else
	constexpr const char *constants_text = "(2.718282, 1.414214, 1.732051, 1.732051)";
#endif // REAL_T_IS_DOUBLE
	CHECK((String)Vector4(Math::E, Math::SQRT2, Math::SQRT3, Math::SQRT3) == constants_text);
}

TEST_CASE("[Vector4] Direction, inverse, modulo, snapping and extremes") {
	constexpr Vector4 vector(1.2, 3.4, 5.6, 1.6);

	expect_near(vector.direction_to(Vector4()), -vector.normalized(), "direction to the origin");
	expect_near(Vector4(1, 1, 1, 1).direction_to(Vector4(2, 2, 2, 2)), Vector4(0.5, 0.5, 0.5, 0.5), "direction along the diagonal");

	expect_near(vector.inverse(), Vector4(1 / 1.2, 1 / 3.4, 1 / 5.6, 1 / 1.6), "inverse of each component");

	expect_near(vector.posmod(2), Vector4(1.2, 1.4, 1.6, 1.6), "posmod of a positive vector");
	expect_near((-vector).posmod(2), Vector4(0.8, 0.6, 0.4, 0.4), "posmod of a negative vector stays positive");
	expect_near(vector.posmodv(Vector4(1, 2, 3, 4)), Vector4(0.2, 1.4, 2.6, 1.6), "posmodv of a positive vector");
	expect_near((-vector).posmodv(Vector4(2, 3, 4, 5)), Vector4(0.8, 2.6, 2.4, 3.4), "posmodv of a negative vector stays positive");

	expect_exact(vector.snapped(Vector4(1, 1, 1, 1)), Vector4(1, 3, 6, 2), "snap to whole numbers rounds");
	expect_exact(vector.snapped(Vector4(0.25, 0.25, 0.25, 0.25)), Vector4(1.25, 3.5, 5.5, 1.5), "snap to a quarter is exact");

	expect_near(vector.min(Vector4(3.0, 2.5, 2.0, 3.4)), Vector4(1.2, 2.5, 2.0, 1.6), "component-wise minimum");
	expect_near(vector.max(Vector4(5.3, 2.0, 3.0, 4.2)), Vector4(5.3, 3.4, 5.6, 4.2), "component-wise maximum");
}

TEST_CASE("[Vector4] Rounding and sign") {
	struct Row {
		Vector4 input;
		Vector4 absolute;
		Vector4 ceiled;
		Vector4 floored;
		Vector4 rounded;
		Vector4 sign;
	};

	const Row rows[] = {
		{ Vector4(1.2, 3.4, 5.6, 1.6), Vector4(1.2, 3.4, 5.6, 1.6), Vector4(2, 4, 6, 2), Vector4(1, 3, 5, 1), Vector4(1, 3, 6, 2), Vector4(1, 1, 1, 1) },
		{ Vector4(1.2, -3.4, -5.6, -1.6), Vector4(1.2, 3.4, 5.6, 1.6), Vector4(2, -3, -5, -1), Vector4(1, -4, -6, -2), Vector4(1, -3, -6, -2), Vector4(1, -1, -1, -1) },
	};

	for (const Row &row : rows) {
		expect_exact(row.input.abs(), row.absolute, "abs");
		expect_exact(row.input.ceil(), row.ceiled, "ceil");
		expect_exact(row.input.floor(), row.floored, "floor");
		expect_exact(row.input.round(), row.rounded, "round");
		expect_exact(row.input.sign(), row.sign, "sign");
	}
}

TEST_CASE("[Vector4] Dot product") {
	constexpr Vector4 unit_x(1, 0, 0, 0);
	constexpr Vector4 unit_y(0, 1, 0, 0);
	constexpr Vector4 a(1.7, 2.3, 1, 9.1);
	constexpr Vector4 b(-8.2, -16, 3, 2.4);

	CHECK(unit_x.dot(unit_y) == 0.0);
	CHECK(unit_x.dot(unit_x) == 1.0);
	CHECK((unit_x * 10).dot(unit_x * 10) == 100.0);
	expect_scalar_near((a * 2).dot(b * 4), (real_t)-25.9 * 8, "dot product of scaled vectors");
}

TEST_CASE("[Vector4] A vector is finite only when every component is") {
	constexpr double not_finite[] = { Math::NaN, Math::INF, -Math::INF };
	constexpr double healthy[4] = { 0, 1, 2, 3 };

	// Each component is read as one base 4 digit. Digit 0 keeps the healthy value and digits 1 to 3 pick a bad value.
	// Code 0 is the all healthy vector. Every other code has at least one bad component.
	for (int code = 0; code < 256; code++) {
		double components[4];
		for (int axis = 0; axis < 4; axis++) {
			const int digit = (code >> (2 * axis)) & 3;
			components[axis] = digit == 0 ? healthy[axis] : not_finite[digit - 1];
		}
		const Vector4 vector(components[0], components[1], components[2], components[3]);
		CHECK_MESSAGE(vector.is_finite() == (code == 0), vformat("Finite check of %s with code %d.", String(vector), code));
	}
}

} // namespace TestVector4

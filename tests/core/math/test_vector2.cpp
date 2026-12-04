/**************************************************************************/
/*  test_vector2.cpp                                                      */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_vector2)

#include "core/math/vector2.h"
#include "core/math/vector2i.h"

namespace TestVector2 {

// The helpers print both vectors when a check fails, so a failure shows the numbers and not only the label.
void expect_exact(const Vector2 &in_actual, const Vector2 &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual == in_expected, vformat("%s: got %s, expected %s", in_label, String(in_actual), String(in_expected)));
}

void expect_near(const Vector2 &in_actual, const Vector2 &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual.is_equal_approx(in_expected), vformat("%s: got %s, expected %s", in_label, String(in_actual), String(in_expected)));
}

void expect_scalar_near(real_t in_actual, real_t in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual == doctest::Approx(in_expected), vformat("%s: got %s, expected %s", in_label, in_actual, in_expected));
}

constexpr Vector2 kUnitX(1, 0);
constexpr Vector2 kUnitY(0, 1);

TEST_CASE("[Vector2] A default vector is zero") {
	static_assert(Vector2() == Vector2(0.0, 0.0), "A default constructed Vector2 must be zero.");
}

TEST_CASE("[Vector2] Angles between vectors") {
	constexpr real_t quarter = (real_t)Math::TAU / 4;
	constexpr real_t eighth = (real_t)Math::TAU / 8;

	expect_scalar_near(kUnitX.angle_to(kUnitY), quarter, "x to y turns a quarter");
	expect_scalar_near(kUnitY.angle_to(kUnitX), -quarter, "y to x turns a quarter back");

	// The angle to a point is the angle of the line that joins the two points.
	expect_scalar_near(kUnitX.angle_to_point(kUnitY), 3 * eighth, "angle from x to the point y");
	expect_scalar_near(kUnitY.angle_to_point(kUnitX), -eighth, "angle from y to the point x");
}

TEST_CASE("[Vector2] Largest and smallest axis") {
	Vector2 vector(1.2, 3.4);
	CHECK(vector.max_axis_index() == Vector2::Axis::AXIS_Y);
	CHECK(vector.min_axis_index() == Vector2::Axis::AXIS_X);
	CHECK(vector[vector.min_axis_index()] == (real_t)1.2);

	vector[Vector2::Axis::AXIS_Y] = 3.7;
	CHECK(vector[Vector2::Axis::AXIS_Y] == (real_t)3.7);
}

TEST_CASE("[Vector2] Interpolation") {
	constexpr Vector2 from(1, 2);
	constexpr Vector2 to(4, 5);

	expect_exact(from.lerp(to, 0.5), Vector2(2.5, 3.5), "lerp halfway");
	expect_near(from.lerp(to, 1.0 / 3.0), Vector2(2, 3), "lerp a third");

	expect_near(from.normalized().slerp(to.normalized(), 0.5), Vector2(0.5389536, 0.8423356), "slerp halfway");
	expect_near(from.normalized().slerp(to.normalized(), 1.0 / 3.0), Vector2(0.5089909, 0.8607719), "slerp a third");
	expect_near(Vector2(5, 0).slerp(Vector2(0, 5), 0.5), Vector2(5, 5) * Math::SQRT12, "slerp of vectors that are not unit length");
	expect_near(Vector2(1, 1).slerp(Vector2(2, 2), 0.5), Vector2(1.5, 1.5), "slerp of parallel vectors");
	expect_exact(Vector2().slerp(Vector2(), 0.5), Vector2(), "slerp of two zero vectors");
	expect_exact(Vector2().slerp(Vector2(1, 1), 0.5), Vector2(0.5, 0.5), "slerp from zero acts like lerp");
	expect_exact(Vector2(1, 1).slerp(Vector2(), 0.5), Vector2(0.5, 0.5), "slerp to zero acts like lerp");
	expect_near(Vector2(4, 6).slerp(Vector2(8, 10), 0.5), Vector2(5.9076471, 8.0791888), "slerp between vectors of different length");

	// The length and the angle of a slerp both land halfway between the ends.
	expect_scalar_near(from.slerp(to, 0.5).length(), 4.3195961, "slerp length is interpolated");
	expect_scalar_near(from.angle_to(from.slerp(to, 0.5)) * 2, from.angle_to(to), "slerp angle is interpolated");

	expect_exact(from.cubic_interpolate(to, Vector2(), Vector2(7, 7), 0.5), Vector2(2.375, 3.5), "cubic interpolation halfway");
	expect_near(from.cubic_interpolate(to, Vector2(), Vector2(7, 7), 1.0 / 3.0), Vector2(1.8518519, 2.9629631), "cubic interpolation a third");
	expect_exact(Vector2(1, 0).move_toward(Vector2(10, 0), 3), Vector2(4, 0), "move toward by a fixed step");
}

TEST_CASE("[Vector2] Length and distance") {
	constexpr Vector2 tens(10, 10);
	constexpr Vector2 other(20, 30);

	CHECK(tens.length_squared() == 200);
	expect_scalar_near(tens.length(), 10 * (real_t)Math::SQRT2, "length of the tens vector");
	CHECK(other.length_squared() == 1300);
	expect_scalar_near(other.length(), 36.0555128, "length of the other vector");
	CHECK(tens.distance_squared_to(other) == 500);
	expect_scalar_near(tens.distance_to(other), 22.3606798, "distance between the vectors");
}

TEST_CASE("[Vector2] Limiting length and clamping") {
	constexpr Vector2 tens(10, 10);
	constexpr Vector2 unit_diagonal(Math::SQRT12, Math::SQRT12);

	expect_near(tens.limit_length(), unit_diagonal, "limit to the default length of one");
	expect_near(tens.limit_length(5), 5 * unit_diagonal, "limit to a length of five");

	expect_near(Vector2(-5, 15).clamp(Vector2(), tens), Vector2(0, 10), "clamp into a box");
	expect_near(tens.clamp(Vector2(0, 15), Vector2(5, 20)), Vector2(5, 15), "clamp where the vector is outside on both axes");
}

TEST_CASE("[Vector2] Normalizing") {
	CHECK(Vector2(1, 0).is_normalized());
	CHECK_FALSE(Vector2(1, 1).is_normalized());

	expect_exact(Vector2(1, 0).normalized(), Vector2(1, 0), "a unit vector stays as it is");
	expect_near(Vector2(1, 1).normalized(), Vector2(Math::SQRT12, Math::SQRT12), "normalize a diagonal");

	Vector2 in_place(3.2, -5.4);
	in_place.normalize();
	expect_exact(in_place, Vector2(3.2, -5.4).normalized(), "normalize in place matches normalized");
	expect_near(in_place, Vector2(0.5098024, -0.8602915), "normalize in place gives the expected unit vector");
}

TEST_CASE("[Vector2] Arithmetic operators") {
	constexpr Vector2 decimal_a(2.3, 4.9);
	constexpr Vector2 decimal_b(1.2, 3.4);
	expect_near(decimal_a + decimal_b, Vector2(3.5, 8.3), "sum of decimals");
	expect_near(decimal_a - decimal_b, Vector2(1.1, 1.5), "difference of decimals");
	expect_near(decimal_a * decimal_b, Vector2(2.76, 16.66), "product of decimals");
	expect_near(decimal_a / decimal_b, Vector2(1.9166667, 1.4411765), "quotient of decimals");
	expect_near(decimal_a * 2, Vector2(4.6, 9.8), "decimals times a scalar");
	expect_near(decimal_a / 2, Vector2(1.15, 2.45), "decimals over a scalar");

	// Powers of two and small integers are exact in binary, so these are checked at compile time without a tolerance.
	constexpr Vector2 power_a(0.75, 1.5);
	constexpr Vector2 power_b(0.5, 0.125);
	static_assert(power_a + power_b == Vector2(1.25, 1.625), "Adding powers of two is exact.");
	static_assert(power_a - power_b == Vector2(0.25, 1.375), "Subtracting powers of two is exact.");
	static_assert(power_a * power_b == Vector2(0.375, 0.1875), "Multiplying powers of two is exact.");
	static_assert(power_a / power_b == Vector2(1.5, 12.0), "Dividing powers of two is exact.");
	static_assert(power_a * 2 == Vector2(1.5, 3), "Scaling powers of two is exact.");
	static_assert(power_a / 2 == Vector2(0.375, 0.75), "Halving powers of two is exact.");

	constexpr Vector2 whole_a(4, 5);
	constexpr Vector2 whole_b(1, 2);
	static_assert(whole_a + whole_b == Vector2(5, 7), "Adding integers is exact.");
	static_assert(whole_a - whole_b == Vector2(3, 3), "Subtracting integers is exact.");
	static_assert(whole_a * whole_b == Vector2(4, 10), "Multiplying integers is exact.");
	static_assert(whole_a / whole_b == Vector2(4, 2.5), "Dividing integers is exact.");
	static_assert(whole_a * 2 == Vector2(8, 10), "Scaling integers is exact.");
	static_assert(whole_a / 2 == Vector2(2, 2.5), "Halving integers is exact.");
}

TEST_CASE("[Vector2] Conversions") {
	constexpr Vector2 decimal_a(2.3, 4.9);
	constexpr Vector2 decimal_b(1.2, 3.4);

	CHECK((Vector2i)decimal_a == Vector2i(2, 4));
	CHECK((Vector2i)decimal_b == Vector2i(1, 3));
	CHECK(Vector2(Vector2i(1, 2)) == Vector2(1, 2));

	CHECK((String)decimal_a == "(2.3, 4.9)");
	CHECK((String)decimal_b == "(1.2, 3.4)");
	CHECK((String)Vector2(9.8, 9.9) == "(9.8, 9.9)");

	// The text carries as many digits as the real type can hold.
#ifdef REAL_T_IS_DOUBLE
	constexpr const char *pi_and_tau_text = "(3.14159265358979, 6.28318530717959)";
#else
	constexpr const char *pi_and_tau_text = "(3.141593, 6.283185)";
#endif // REAL_T_IS_DOUBLE
	CHECK((String)Vector2(Math::PI, Math::TAU) == pi_and_tau_text);
}

TEST_CASE("[Vector2] Direction, inverse, modulo, rotation, snapping and extremes") {
	constexpr Vector2 vector(1.2, 3.4);

	expect_scalar_near(vector.aspect(), (real_t)1.2 / (real_t)3.4, "aspect is width over height");

	expect_near(vector.direction_to(Vector2()), -vector.normalized(), "direction to the origin");
	expect_near(Vector2(1, 1).direction_to(Vector2(2, 2)), Vector2(Math::SQRT12, Math::SQRT12), "direction along the diagonal");

	expect_near(vector.inverse(), Vector2(1 / 1.2, 1 / 3.4), "inverse of each component");

	expect_near(vector.posmod(2), Vector2(1.2, 1.4), "posmod of a positive vector");
	expect_near((-vector).posmod(2), Vector2(0.8, 0.6), "posmod of a negative vector stays positive");
	expect_near(vector.posmodv(Vector2(1, 2)), Vector2(0.2, 1.4), "posmodv of a positive vector");
	expect_near((-vector).posmodv(Vector2(2, 3)), Vector2(0.8, 2.6), "posmodv of a negative vector stays positive");

	expect_near(vector.rotated(Math::TAU), vector, "a full turn changes nothing");
	expect_near(vector.rotated(Math::TAU / 4), Vector2(-3.4, 1.2), "a quarter turn");
	expect_near(vector.rotated(Math::TAU / 3), Vector2(-3.5444864, -0.6607695), "a third of a turn");
	expect_near(vector.rotated(Math::TAU / 2), vector.rotated(Math::TAU / -2), "half a turn either way ends in the same place");

	expect_exact(vector.snapped(Vector2(1, 1)), Vector2(1, 3), "snap to whole numbers rounds");
	expect_exact(Vector2(3.4, 5.6).snapped(Vector2(1, 1)), Vector2(3, 6), "snap to whole numbers rounds both ways");
	expect_exact(vector.snapped(Vector2(0.25, 0.25)), Vector2(1.25, 3.5), "snap to a quarter is exact");

	expect_near(vector.min(Vector2(3.0, 2.5)), Vector2(1.2, 2.5), "component-wise minimum");
	expect_near(vector.max(Vector2(5.3, 2.0)), Vector2(5.3, 3.4), "component-wise maximum");
}

TEST_CASE("[Vector2] Bounce, reflect, project and slide") {
	constexpr Vector2 vector(1.2, 3.4);
	constexpr Vector2 normal(0.9587981127, 0.2840883297);
	constexpr real_t plane_offset = 99.1;

	expect_exact(vector.bounce(kUnitY), Vector2(1.2, -3.4), "bounce off a floor");
	expect_near(vector.bounce(normal), Vector2(-2.8585120, 2.1974779), "bounce off a slanted plane");
	expect_exact(vector.reflect(kUnitY), Vector2(-1.2, 3.4), "reflect across a floor");
	expect_near(vector.reflect(normal), Vector2(2.8585120, -2.1974779), "reflect across a slanted plane");
	expect_exact(vector.project(kUnitY), Vector2(0, 3.4), "project on y keeps only y");
	expect_near(vector.project(normal), Vector2(2.0292560, 0.6012610), "project on a slanted normal");
	expect_near(normal.plane_project(plane_offset, vector), Vector2(94.1876355, 30.9518920), "plane_project on a plane at a distance");
	expect_exact(vector.slide(kUnitY), Vector2(1.2, 0), "slide along a floor drops y");
	expect_near(vector.slide(normal), Vector2(-0.8292560, 2.7987390), "slide along a slanted plane");

	// These methods need a unit normal. Checking it costs time, so the test only runs where the checks are built in.
#ifdef MATH_CHECKS
	constexpr Vector2 non_unit_normal(5.4, 1.6);
	MUTE_ERROR_PRINTING;
	expect_near(vector.bounce(non_unit_normal), Vector2(), "bounce refuses a normal that is not unit length");
	expect_near(vector.reflect(non_unit_normal), Vector2(), "reflect refuses a normal that is not unit length");
	expect_near(vector.slide(non_unit_normal), Vector2(), "slide refuses a normal that is not unit length");
	UNMUTE_ERROR_PRINTING;
#endif // MATH_CHECKS
}

TEST_CASE("[Vector2] Rounding and sign") {
	struct Row {
		Vector2 input;
		Vector2 absolute;
		Vector2 ceiled;
		Vector2 floored;
		Vector2 rounded;
		Vector2 sign;
	};

	const Row rows[] = {
		{ Vector2(1.2, 5.6), Vector2(1.2, 5.6), Vector2(2, 6), Vector2(1, 5), Vector2(1, 6), Vector2(1, 1) },
		{ Vector2(1.2, -5.6), Vector2(1.2, 5.6), Vector2(2, -5), Vector2(1, -6), Vector2(1, -6), Vector2(1, -1) },
	};

	for (const Row &row : rows) {
		expect_exact(row.input.abs(), row.absolute, "abs");
		expect_exact(row.input.ceil(), row.ceiled, "ceil");
		expect_exact(row.input.floor(), row.floored, "floor");
		expect_exact(row.input.round(), row.rounded, "round");
		expect_exact(row.input.sign(), row.sign, "sign");
	}
}

TEST_CASE("[Vector2] Cross and dot products") {
	constexpr Vector2 a(3.5, 8.5);
	constexpr Vector2 b(5.2, 4.6);

	CHECK(kUnitX.cross(kUnitY) == 1);
	CHECK(kUnitY.cross(kUnitX) == -1);
	expect_scalar_near(a.cross(b), -28.1, "cross product of two vectors");
	expect_scalar_near(Vector2(-a.x, a.y).cross(Vector2(b.x, -b.y)), -28.1, "cross product of the mirrored vectors");

	CHECK(kUnitX.dot(kUnitY) == 0.0);
	CHECK(kUnitX.dot(kUnitX) == 1.0);
	CHECK((kUnitX * 10).dot(kUnitX * 10) == 100.0);
	expect_scalar_near(a.dot(b), 57.3, "dot product of two vectors");
	expect_scalar_near(Vector2(-a.x, a.y).dot(Vector2(b.x, -b.y)), -57.3, "dot product of the mirrored vectors");
}

TEST_CASE("[Vector2] A vector is finite only when every component is") {
	constexpr double not_finite[] = { Math::NaN, Math::INF, -Math::INF };

	CHECK(Vector2(0, 1).is_finite());

	for (const double bad : not_finite) {
		CHECK_FALSE_MESSAGE(Vector2(bad, 1).is_finite(), "A bad x makes the vector not finite.");
		CHECK_FALSE_MESSAGE(Vector2(0, bad).is_finite(), "A bad y makes the vector not finite.");
	}

	for (const double bad_x : not_finite) {
		for (const double bad_y : not_finite) {
			CHECK_FALSE_MESSAGE(Vector2(bad_x, bad_y).is_finite(), "Two bad components make the vector not finite.");
		}
	}
}

} // namespace TestVector2

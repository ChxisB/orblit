/**************************************************************************/
/*  test_vector3.cpp                                                      */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_vector3)

#include "core/math/vector3.h"

namespace TestVector3 {

// The helpers print both vectors when a check fails, so a failure shows the numbers and not only the label.
void expect_exact(const Vector3 &in_actual, const Vector3 &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual == in_expected, vformat("%s: got %s, expected %s", in_label, String(in_actual), String(in_expected)));
}

void expect_near(const Vector3 &in_actual, const Vector3 &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual.is_equal_approx(in_expected), vformat("%s: got %s, expected %s", in_label, String(in_actual), String(in_expected)));
}

void expect_scalar_near(real_t in_actual, real_t in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual == doctest::Approx(in_expected), vformat("%s: got %s, expected %s", in_label, in_actual, in_expected));
}

constexpr Vector3 kUnitX(1, 0, 0);
constexpr Vector3 kUnitY(0, 1, 0);
constexpr Vector3 kUnitZ(0, 0, 1);

TEST_CASE("[Vector3] A default vector is zero") {
	static_assert(Vector3() == Vector3(0.0, 0.0, 0.0), "A default constructed Vector3 must be zero.");
}

TEST_CASE("[Vector3] Angles between vectors") {
	constexpr Vector3 diagonal_yz(0, 1, 1);
	constexpr real_t quarter = (real_t)Math::TAU / 4;
	constexpr real_t eighth = (real_t)Math::TAU / 8;

	expect_scalar_near(kUnitX.angle_to(kUnitY), quarter, "x to y");
	expect_scalar_near(kUnitX.angle_to(diagonal_yz), quarter, "x to the yz diagonal");
	expect_scalar_near(diagonal_yz.angle_to(kUnitX), quarter, "the yz diagonal to x");
	expect_scalar_near(kUnitY.angle_to(diagonal_yz), eighth, "y to the yz diagonal");

	expect_scalar_near(kUnitX.signed_angle_to(kUnitY, kUnitY), quarter, "signed x to y around y is positive");
	expect_scalar_near(kUnitX.signed_angle_to(diagonal_yz, kUnitY), -quarter, "signed x to the yz diagonal around y");
	expect_scalar_near(diagonal_yz.signed_angle_to(kUnitX, kUnitY), quarter, "signed yz diagonal to x around y");
}

TEST_CASE("[Vector3] Largest and smallest axis") {
	Vector3 vector(1.2, 3.4, 5.6);
	CHECK(vector.max_axis_index() == Vector3::Axis::AXIS_Z);
	CHECK(vector.min_axis_index() == Vector3::Axis::AXIS_X);
	CHECK(vector[vector.max_axis_index()] == (real_t)5.6);
	CHECK(vector[vector.min_axis_index()] == (real_t)1.2);

	vector[Vector3::Axis::AXIS_Y] = 3.7;
	CHECK(vector[Vector3::Axis::AXIS_Y] == (real_t)3.7);
	CHECK(vector.y == (real_t)3.7);
}

TEST_CASE("[Vector3] Interpolation") {
	constexpr Vector3 from(1, 2, 3);
	constexpr Vector3 to(4, 5, 6);

	expect_exact(from.lerp(to, 0.5), Vector3(2.5, 3.5, 4.5), "lerp halfway");
	expect_near(from.lerp(to, 1.0 / 3.0), Vector3(2, 3, 4), "lerp a third");

	expect_near(from.normalized().slerp(to.normalized(), 0.5), Vector3(0.3638668, 0.5556982, 0.7475296), "slerp halfway");
	expect_near(from.normalized().slerp(to.normalized(), 1.0 / 3.0), Vector3(0.3321198, 0.5494137, 0.7667078), "slerp a third");
	expect_near(Vector3(5, 0, 0).slerp(Vector3(0, 3, 4), 0.5), Vector3(3.5355339, 2.1213205, 2.8284273), "slerp of vectors that are not unit length");
	expect_near(Vector3(1, 1, 1).slerp(Vector3(2, 2, 2), 0.5), Vector3(1.5, 1.5, 1.5), "slerp of parallel vectors");
	expect_exact(Vector3().slerp(Vector3(), 0.5), Vector3(), "slerp of two zero vectors");
	expect_exact(Vector3().slerp(Vector3(1, 1, 1), 0.5), Vector3(0.5, 0.5, 0.5), "slerp from zero acts like lerp");
	expect_exact(Vector3(1, 1, 1).slerp(Vector3(), 0.5), Vector3(0.5, 0.5, 0.5), "slerp to zero acts like lerp");
	expect_near(Vector3(4, 6, 2).slerp(Vector3(8, 10, 3), 0.5), Vector3(5.9019422, 8.0675869, 2.5583079), "slerp between vectors of different length");

	// The length and the angle of a slerp both land halfway between the ends.
	expect_scalar_near(from.slerp(to, 0.5).length(), 6.2583109, "slerp length is interpolated");
	expect_scalar_near(from.angle_to(from.slerp(to, 0.5)) * 2, from.angle_to(to), "slerp angle is interpolated");

	expect_exact(from.cubic_interpolate(to, Vector3(), Vector3(7, 7, 7), 0.5), Vector3(2.375, 3.5, 4.625), "cubic interpolation halfway");
	expect_near(from.cubic_interpolate(to, Vector3(), Vector3(7, 7, 7), 1.0 / 3.0), Vector3(1.8518519, 2.9629631, 4.0740743), "cubic interpolation a third");
	expect_exact(Vector3(1, 0, 0).move_toward(Vector3(10, 0, 0), 3), Vector3(4, 0, 0), "move toward by a fixed step");
}

TEST_CASE("[Vector3] Length and distance") {
	constexpr Vector3 tens(10, 10, 10);
	constexpr Vector3 other(20, 30, 40);

	CHECK(tens.length_squared() == 300);
	expect_scalar_near(tens.length(), 10 * (real_t)Math::SQRT3, "length of the tens vector");
	CHECK(other.length_squared() == 2900);
	expect_scalar_near(other.length(), 53.8516481, "length of the other vector");
	CHECK(tens.distance_squared_to(other) == 1400);
	expect_scalar_near(tens.distance_to(other), 37.4165739, "distance between the vectors");
}

TEST_CASE("[Vector3] Limiting length and clamping") {
	constexpr Vector3 tens(10, 10, 10);
	constexpr Vector3 unit_diagonal(Math::SQRT13, Math::SQRT13, Math::SQRT13);

	expect_near(tens.limit_length(), unit_diagonal, "limit to the default length of one");
	expect_near(tens.limit_length(5), 5 * unit_diagonal, "limit to a length of five");

	expect_exact(Vector3(-5, 5, 15).clamp(Vector3(), tens), Vector3(0, 5, 10), "clamp into a box");
	expect_exact(tens.clamp(Vector3(0, 10, 15), Vector3(5, 10, 20)), Vector3(5, 10, 15), "clamp where the vector is outside on two axes");
}

TEST_CASE("[Vector3] Normalizing") {
	CHECK(Vector3(1, 0, 0).is_normalized());
	CHECK_FALSE(Vector3(1, 1, 1).is_normalized());

	expect_exact(Vector3(1, 0, 0).normalized(), Vector3(1, 0, 0), "a unit vector stays as it is");
	expect_near(Vector3(1, 1, 0).normalized(), Vector3(Math::SQRT12, Math::SQRT12, 0), "normalize a flat diagonal");
	expect_near(Vector3(1, 1, 1).normalized(), Vector3(Math::SQRT13, Math::SQRT13, Math::SQRT13), "normalize a cube diagonal");

	Vector3 in_place(3.2, -5.4, 6);
	in_place.normalize();
	expect_exact(in_place, Vector3(3.2, -5.4, 6).normalized(), "normalize in place matches normalized");
	expect_near(in_place, Vector3(0.3685228, -0.6218821, 0.6909802), "normalize in place gives the expected unit vector");
}

TEST_CASE("[Vector3] Arithmetic operators") {
	constexpr Vector3 decimals_a(2.3, 4.9, 7.8);
	constexpr Vector3 decimals_b(1.2, 3.4, 5.6);
	constexpr Vector3 fractions_a(0.75, 1.5, 0.625);
	constexpr Vector3 fractions_b(0.5, 0.125, 0.25);
	constexpr Vector3 whole_a(4, 5, 9);
	constexpr Vector3 whole_b(1, 2, 3);

	// Powers of two and whole numbers are exact in binary, so those cases are checked at compile time.
	expect_near(decimals_a + decimals_b, Vector3(3.5, 8.3, 13.4), "decimal sum");
	static_assert(fractions_a + fractions_b == Vector3(1.25, 1.625, 0.875), "Sums of powers of two are exact.");
	static_assert(whole_a + whole_b == Vector3(5, 7, 12), "Sums of whole numbers are exact.");

	expect_near(decimals_a - decimals_b, Vector3(1.1, 1.5, 2.2), "decimal difference");
	static_assert(fractions_a - fractions_b == Vector3(0.25, 1.375, 0.375), "Differences of powers of two are exact.");
	static_assert(whole_a - whole_b == Vector3(3, 3, 6), "Differences of whole numbers are exact.");

	expect_near(decimals_a * decimals_b, Vector3(2.76, 16.66, 43.68), "decimal product");
	static_assert(fractions_a * fractions_b == Vector3(0.375, 0.1875, 0.15625), "Products of powers of two are exact.");
	static_assert(whole_a * whole_b == Vector3(4, 10, 27), "Products of whole numbers are exact.");

	expect_near(decimals_a / decimals_b, Vector3(1.9166667, 1.4411765, 1.3928571), "decimal quotient");
	static_assert(fractions_a / fractions_b == Vector3(1.5, 12.0, 2.5), "Quotients of powers of two are exact.");
	static_assert(whole_a / whole_b == Vector3(4, 2.5, 3), "Quotients of whole numbers are exact.");

	expect_near(decimals_a * 2, Vector3(4.6, 9.8, 15.6), "decimal scaled up");
	static_assert(fractions_a * 2 == Vector3(1.5, 3, 1.25), "Doubling powers of two is exact.");
	static_assert(whole_a * 2 == Vector3(8, 10, 18), "Doubling whole numbers is exact.");

	expect_near(decimals_a / 2, Vector3(1.15, 2.45, 3.9), "decimal scaled down");
	static_assert(fractions_a / 2 == Vector3(0.375, 0.75, 0.3125), "Halving powers of two is exact.");
	static_assert(whole_a / 2 == Vector3(2, 2.5, 4.5), "Halving whole numbers is exact.");
}

TEST_CASE("[Vector3] Conversions") {
	constexpr Vector3 decimals_a(2.3, 4.9, 7.8);
	constexpr Vector3 decimals_b(1.2, 3.4, 5.6);

	// Converting to integers cuts the fraction off.
	CHECK((Vector3i)decimals_a == Vector3i(2, 4, 7));
	CHECK((Vector3i)decimals_b == Vector3i(1, 3, 5));
	CHECK(Vector3(Vector3i(1, 2, 3)) == Vector3(1, 2, 3));

	CHECK((String)decimals_a == "(2.3, 4.9, 7.8)");
	CHECK((String)decimals_b == "(1.2, 3.4, 5.6)");
	CHECK((String)Vector3(9.7, 9.8, 9.9) == "(9.7, 9.8, 9.9)");

	// Text output has a fixed number of digits, which depends on the size of real_t.
#ifdef REAL_T_IS_DOUBLE
	CHECK((String)Vector3(Math::E, Math::SQRT2, Math::SQRT3) == "(2.71828182845905, 1.4142135623731, 1.73205080756888)");
#else
	CHECK((String)Vector3(Math::E, Math::SQRT2, Math::SQRT3) == "(2.718282, 1.414214, 1.732051)");
#endif // REAL_T_IS_DOUBLE
}

TEST_CASE("[Vector3] Direction, inverse, modulo, rotation, snapping and extremes") {
	constexpr Vector3 vector(1.2, 3.4, 5.6);

	expect_near(vector.direction_to(Vector3()), -vector.normalized(), "direction to the origin");
	expect_near(Vector3(1, 1, 1).direction_to(Vector3(2, 2, 2)), Vector3(Math::SQRT13, Math::SQRT13, Math::SQRT13), "direction along the diagonal");
	expect_near(vector.inverse(), Vector3(1 / 1.2, 1 / 3.4, 1 / 5.6), "component-wise inverse");

	expect_near(vector.posmod(2), Vector3(1.2, 1.4, 1.6), "modulo by two");
	expect_near((-vector).posmod(2), Vector3(0.8, 0.6, 0.4), "modulo of negative values stays positive");
	expect_near(vector.posmodv(Vector3(1, 2, 3)), Vector3(0.2, 1.4, 2.6), "modulo by a vector");
	expect_near((-vector).posmodv(Vector3(2, 3, 4)), Vector3(0.8, 2.6, 2.4), "modulo of negative values by a vector");

	expect_near(vector.rotated(kUnitY, Math::TAU), vector, "a full turn changes nothing");
	expect_near(vector.rotated(kUnitY, Math::TAU / 4), Vector3(5.6, 3.4, -1.2), "quarter turn around y");
	expect_near(vector.rotated(kUnitX, Math::TAU / 3), Vector3(1.2, -6.5497423, 0.1444864), "third of a turn around x");
	expect_near(vector.rotated(kUnitZ, Math::TAU / 2), vector.rotated(kUnitZ, -Math::TAU / 2), "half turns either way meet");

	expect_exact(vector.snapped(Vector3(1, 1, 1)), Vector3(1, 3, 6), "snapping to whole numbers rounds");
	expect_exact(vector.snapped(Vector3(0.25, 0.25, 0.25)), Vector3(1.25, 3.5, 5.5), "snapping to quarters is exact");

	expect_near(vector.min(Vector3(3.0, 2.5, 2.0)), Vector3(1.2, 2.5, 2.0), "component-wise minimum");
	expect_near(vector.max(Vector3(5.3, 2.0, 3.0)), Vector3(5.3, 3.4, 5.6), "component-wise maximum");
}

TEST_CASE("[Vector3] Bounce, reflect, project and slide") {
	constexpr Vector3 vector(1.2, 3.4, 5.6);
	constexpr Vector3 normal(0.8876346, 0.2630028, 0.3780666);

	expect_exact(vector.bounce(kUnitY), Vector3(1.2, -3.4, 5.6), "bounce off a floor");
	expect_near(vector.bounce(normal), Vector3(-6.0369630, 1.2557147, 2.5175898), "bounce off a slanted plane");
	expect_exact(vector.reflect(kUnitY), Vector3(-1.2, 3.4, -5.6), "reflect in a floor");
	expect_near(vector.reflect(normal), Vector3(6.0369630, -1.2557147, -2.5175898), "reflect in a slanted plane");
	expect_exact(vector.project(kUnitY), Vector3(0, 3.4, 0), "project on an axis keeps one component");
	expect_near(vector.project(normal), Vector3(3.6184815, 1.0721427, 1.5412051), "project on a slanted normal");
	expect_exact(vector.slide(kUnitY), Vector3(1.2, 0, 5.6), "slide along a floor drops the height");
	expect_near(vector.slide(normal), Vector3(-2.4184815, 2.3278573, 4.0587949), "slide along a slanted plane");

#ifdef MATH_CHECKS
	// These operations need a unit normal. With any other vector they print an error and give zero.
	constexpr Vector3 not_a_normal(5.4, 1.6, 2.3);
	MUTE_ERROR_PRINTING;
	expect_near(vector.bounce(not_a_normal), Vector3(), "bounce needs a unit normal");
	expect_near(vector.reflect(not_a_normal), Vector3(), "reflect needs a unit normal");
	expect_near(vector.slide(not_a_normal), Vector3(), "slide needs a unit normal");
	UNMUTE_ERROR_PRINTING;
#endif // MATH_CHECKS
}

TEST_CASE("[Vector3] Rounding and sign") {
	constexpr Vector3 positive(1.2, 3.4, 5.6);
	constexpr Vector3 mixed(1.2, -3.4, -5.6);

	expect_exact(positive.abs(), positive, "abs of positive values");
	expect_exact(mixed.abs(), positive, "abs of mixed values");
	expect_exact(positive.ceil(), Vector3(2, 4, 6), "ceil of positive values");
	expect_exact(mixed.ceil(), Vector3(2, -3, -5), "ceil of mixed values");
	expect_exact(positive.floor(), Vector3(1, 3, 5), "floor of positive values");
	expect_exact(mixed.floor(), Vector3(1, -4, -6), "floor of mixed values");
	expect_exact(positive.round(), Vector3(1, 3, 6), "round of positive values");
	expect_exact(mixed.round(), Vector3(1, -3, -6), "round of mixed values");
	expect_exact(positive.sign(), Vector3(1, 1, 1), "sign of positive values");
	expect_exact(mixed.sign(), Vector3(1, -1, -1), "sign of mixed values");
}

TEST_CASE("[Vector3] Cross and dot products") {
	constexpr Vector3 a(3.5, 8.5, 2.3);
	constexpr Vector3 b(5.2, 4.6, 7.8);

	expect_exact(kUnitX.cross(kUnitY), kUnitZ, "x cross y is z");
	expect_exact(kUnitY.cross(kUnitX), -kUnitZ, "y cross x is negative z");
	expect_exact(kUnitY.cross(kUnitZ), kUnitX, "y cross z is x");
	expect_exact(kUnitZ.cross(kUnitX), kUnitY, "z cross x is y");
	expect_near(a.cross(b), Vector3(55.72, -15.34, -28.1), "cross of two arbitrary vectors");
	expect_near(Vector3(-a.x, a.y, -a.z).cross(Vector3(b.x, -b.y, b.z)), Vector3(55.72, 15.34, -28.1), "cross with mirrored vectors");

	CHECK(kUnitX.dot(kUnitY) == 0.0);
	CHECK(kUnitX.dot(kUnitX) == 1.0);
	CHECK((kUnitX * 10).dot(kUnitX * 10) == 100.0);
	expect_scalar_near(a.dot(b), 75.24, "dot of two arbitrary vectors");
	expect_scalar_near(Vector3(-a.x, a.y, -a.z).dot(Vector3(b.x, -b.y, b.z)), -75.24, "dot with mirrored vectors");
}

TEST_CASE("[Vector3] A vector is finite only when every component is") {
	constexpr double not_finite[] = { Math::NaN, Math::INF, -Math::INF };

	CHECK(Vector3(0, 1, 2).is_finite());

	for (const double bad : not_finite) {
		CHECK_FALSE(Vector3(bad, 1, 2).is_finite());
		CHECK_FALSE(Vector3(0, bad, 2).is_finite());
		CHECK_FALSE(Vector3(0, 1, bad).is_finite());

		for (const double other_bad : not_finite) {
			CHECK_FALSE(Vector3(bad, other_bad, 2).is_finite());
			CHECK_FALSE(Vector3(bad, 1, other_bad).is_finite());
			CHECK_FALSE(Vector3(0, bad, other_bad).is_finite());

			for (const double third_bad : not_finite) {
				CHECK_FALSE(Vector3(bad, other_bad, third_bad).is_finite());
			}
		}
	}
}

} // namespace TestVector3

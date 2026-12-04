/**************************************************************************/
/*  test_transform_planar.cpp                                             */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_transform_planar)

#include "core/math/transform_planar.h"

namespace TestTransform2D {

// Every component differs, so a swapped column or a dropped origin changes the result.
constexpr Transform2D kSample(Vector2(1, 2), Vector2(3, 4), Vector2(5, 6));

void expect_same(const Transform2D &in_actual, const Transform2D &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual == in_expected, vformat("%s: got %s, expected %s.", in_label, String(in_actual), String(in_expected)));
}

// Doing an operation in global space is the same as multiplying by it on the left.
// Doing it in local space is the same as multiplying by it on the right.
void expect_global_and_local(const Transform2D &in_global_result, const Transform2D &in_local_result, const Transform2D &in_operation) {
	expect_same(in_global_result, in_operation * kSample, "global result against left product");
	expect_same(in_local_result, kSample * in_operation, "local result against right product");
}

TEST_CASE("[Transform2D] The default transform is the identity") {
	expect_same(Transform2D(), Transform2D(Vector2(1, 0), Vector2(0, 1), Vector2(0, 0)), "default constructor");
}

TEST_CASE("[Transform2D] Copying keeps every component") {
	expect_same(Transform2D(kSample), kSample, "copy constructor");
}

TEST_CASE("[Transform2D] Rotation and position constructor") {
	constexpr float rotation = Math::PI / 4;
	constexpr Vector2 translation(20, -20);

	expect_same(Transform2D(rotation, translation), Transform2D().rotated(rotation).translated(translation), "rotation and position");
}

TEST_CASE("[Transform2D] Rotation, scale, skew and position constructor") {
	constexpr float rotation = Math::PI / 2;
	constexpr Vector2 scale(2, 0.5);
	constexpr float skew = Math::PI / 4;
	constexpr Vector2 translation(30, 0);

	Transform2D expected = Transform2D().scaled(scale).rotated(rotation).translated(translation);
	expected.set_skew(skew);

	const Transform2D built(rotation, scale, skew, translation);
	CHECK_MESSAGE(built.is_equal_approx(expected), vformat("got %s, expected %s.", String(built), String(expected)));
}

TEST_CASE("[Transform2D] Raw value constructor fills the columns in order") {
	constexpr Transform2D from_values(1, 2, 3, 4, 5, 6);

	static_assert(from_values == kSample, "Six numbers fill the x column, the y column and then the origin.");
}

TEST_CASE("[Transform2D] Transforming a point") {
	constexpr Vector2 point(2, 3);

	// The point is x * column x + y * column y + origin.
	CHECK_MESSAGE(kSample.xform(point) == Vector2(1 * 2 + 3 * 3 + 5, 2 * 2 + 4 * 3 + 6), "xform adds the origin.");
	CHECK_MESSAGE(kSample.basis_xform(point) == Vector2(1 * 2 + 3 * 3, 2 * 2 + 4 * 3), "basis_xform leaves the origin out.");

	constexpr Transform2D without_origin(Vector2(1, 2), Vector2(3, 4), Vector2(0, 0));
	CHECK_MESSAGE(without_origin.basis_xform(point) == without_origin.xform(point), "Both agree when the origin is zero.");
}

TEST_CASE("[Transform2D] The affine inverse undoes itself") {
	const Transform2D inverse = kSample.affine_inverse();

	expect_same(inverse.affine_inverse(), kSample, "inverse of the inverse");
	CHECK_MESSAGE((kSample * inverse).is_equal_approx(Transform2D()), "A transform times its inverse is the identity.");
}

TEST_CASE("[Transform2D] Orthonormalizing gives unit perpendicular axes") {
	const Transform2D result = kSample.orthonormalized();

	CHECK_MESSAGE(Math::is_equal_approx(result[0].length_squared(), 1), "The x axis has length 1.");
	CHECK_MESSAGE(Math::is_equal_approx(result[1].length_squared(), 1), "The y axis has length 1.");

	// The rows of the basis, read as vectors, must also be unit and perpendicular.
	const Vector2 row_x(result[0].x, result[1].x);
	const Vector2 row_y(result[0].y, result[1].y);
	CHECK(Math::is_equal_approx(result.tdotx(row_x), 1));
	CHECK(Math::is_equal_approx(result.tdotx(row_y), 0));
	CHECK(Math::is_equal_approx(result.tdoty(row_x), 0));
	CHECK(Math::is_equal_approx(result.tdoty(row_y), 1));
}

TEST_CASE("[Transform2D] Translating") {
	constexpr Vector2 offset(1, 2);
	const Transform2D translation = Transform2D().translated(offset);

	expect_same(Transform2D().translated(offset), Transform2D().translated_local(offset), "identity in both spaces");
	expect_global_and_local(kSample.translated(offset), kSample.translated_local(offset), translation);
}

TEST_CASE("[Transform2D] Scaling") {
	constexpr Vector2 factors(1, 2);
	const Transform2D scaling = Transform2D().scaled(factors);

	expect_same(Transform2D().scaled(factors), Transform2D().scaled_local(factors), "identity in both spaces");
	expect_global_and_local(kSample.scaled(factors), kSample.scaled_local(factors), scaling);
}

TEST_CASE("[Transform2D] Rotating") {
	constexpr real_t angle = 1.0;
	const Transform2D rotation = Transform2D().rotated(angle);

	expect_same(Transform2D().rotated(angle), Transform2D().rotated_local(angle), "identity in both spaces");
	expect_global_and_local(kSample.rotated(angle), kSample.rotated_local(angle), rotation);
}

TEST_CASE("[Transform2D] Interpolating halfway") {
	const Transform2D target(Math::deg_to_rad(170.0), Vector2(3.6, 8.0), Math::deg_to_rad(20.0), Vector2(2.4, 6.8));
	// Each part of the identity moves half of the way to the target. Scale starts at 1 and the others at 0.
	const Transform2D halfway(Math::deg_to_rad(85.0), Vector2(2.3, 4.5), Math::deg_to_rad(10.0), Vector2(1.2, 3.4));

	const Transform2D from_identity = Transform2D().interpolate_with(target, 0.5);
	CHECK(from_identity.get_origin().is_equal_approx(halfway.get_origin()));
	CHECK(from_identity.get_rotation() == doctest::Approx(halfway.get_rotation()));
	CHECK(from_identity.get_scale().is_equal_approx(halfway.get_scale()));
	CHECK(from_identity.get_skew() == doctest::Approx(halfway.get_skew()));
	CHECK(from_identity.is_equal_approx(halfway));

	// Halfway is the same point when walking from the target to the identity.
	CHECK(target.interpolate_with(Transform2D(), 0.5).is_equal_approx(halfway));
}

TEST_CASE("[Transform2D] One infinite column makes the transform non finite") {
	constexpr Vector2 finite(0, 1);
	constexpr Vector2 not_a_number(Math::NaN, Math::NaN);

	// Each bit of the mask replaces one column with the bad vector. Only mask 0 keeps every column finite.
	for (int mask = 0; mask < 8; mask++) {
		const Transform2D transform(mask & 1 ? not_a_number : finite, mask & 2 ? not_a_number : finite, mask & 4 ? not_a_number : finite);
		CHECK_MESSAGE(transform.is_finite() == (mask == 0), vformat("Bad column mask %d.", mask));
	}
}

TEST_CASE("[Transform2D] Conformal checks") {
	struct Row {
		const char *name;
		Transform2D transform;
		bool conformal; // Perpendicular axes of the same length, flipped or not.
	};

	const Row rows[] = {
		{ "identity", Transform2D(), true },
		{ "rotation only", Transform2D(1.2, Vector2()), true },
		{ "flip only", Transform2D(Vector2(1, 0), Vector2(0, -1), Vector2()), true },
		{ "uniform scale", Transform2D(Vector2(1.2, 0), Vector2(0, 1.2), Vector2()), true },
		{ "flip, rotation and uniform scale", Transform2D(Vector2(1.2, 3.4), Vector2(3.4, -1.2), Vector2()), true },
		{ "non uniform scale", Transform2D(Vector2(1.2, 0), Vector2(0, 3.4), Vector2()), false },
		{ "X axis skewed 45 degrees", Transform2D(Vector2(Math::SQRT12, Math::SQRT12), Vector2(0, 1), Vector2()), false },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(row.transform.is_conformal() == row.conformal, vformat("is_conformal of %s should be %s.", row.name, row.conformal ? "true" : "false"));
	}
}

} // namespace TestTransform2D

/**************************************************************************/
/*  test_transform_spatial.cpp                                            */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_transform_spatial)

#include "core/math/transform_spatial.h"

namespace TestTransform3D {

// A transform with no symmetry, so a mix up of the multiplication order shows.
Transform3D make_asymmetric_transform() {
	return Transform3D(Basis(Vector3(1, 2, 3), Vector3(4, 5, 6), Vector3(7, 8, 9)), Vector3(10, 11, 12));
}

// The same step applied on the global side and on the local side of one transform.
struct Applied {
	Transform3D global;
	Transform3D local;
};

// A global step equals multiplying the step on the left, and a local step equals multiplying it on the right.
// On the identity both give the step itself.
void expect_global_and_local(const Applied &in_on_identity, const Applied &in_on_other, const Transform3D &in_other, const String &in_label) {
	const Transform3D &step = in_on_identity.global;
	CHECK_MESSAGE(in_on_identity.global == in_on_identity.local, vformat("%s: both sides give the same step on the identity.", in_label));
	CHECK_MESSAGE(in_on_other.global == step * in_other, vformat("%s: a global step is a left product.", in_label));
	CHECK_MESSAGE(in_on_other.local == in_other * step, vformat("%s: a local step is a right product.", in_label));
}

// A half turn about the y axis flips x and z, so the basis has -1 in those two places.
Transform3D make_half_turn_about_y(const Vector3 &in_origin) {
	Transform3D result;
	result.origin = in_origin;
	result.basis[0] = Vector3(-1, 0, 0);
	result.basis[2] = Vector3(0, 0, -1);
	return result;
}

TEST_CASE("[Transform3D] Translating") {
	const Vector3 offset(1, 2, 3);
	const Transform3D other = make_asymmetric_transform();
	const Transform3D identity;

	expect_global_and_local({ identity.translated(offset), identity.translated_local(offset) }, { other.translated(offset), other.translated_local(offset) }, other, "translation");
}

TEST_CASE("[Transform3D] Scaling") {
	const Vector3 scale(1, 2, 3);
	const Transform3D other = make_asymmetric_transform();
	const Transform3D identity;

	expect_global_and_local({ identity.scaled(scale), identity.scaled_local(scale) }, { other.scaled(scale), other.scaled_local(scale) }, other, "scaling");
}

TEST_CASE("[Transform3D] Rotating") {
	const Vector3 axis = Vector3(1, 2, 3).normalized();
	const real_t angle = 1.0;
	const Transform3D other = make_asymmetric_transform();
	const Transform3D identity;

	expect_global_and_local({ identity.rotated(axis, angle), identity.rotated_local(axis, angle) }, { other.rotated(axis, angle), other.rotated_local(axis, angle) }, other, "rotation");
}

TEST_CASE("[Transform3D] is_finite()") {
	const Vector3 finite_vector(0, 1, 2);
	const Vector3 nan_vector(Math::NaN, Math::NaN, Math::NaN);
	const Basis finite_basis(finite_vector, finite_vector, finite_vector);
	const Basis nan_basis(nan_vector, nan_vector, nan_vector);

	CHECK_MESSAGE(Transform3D(finite_basis, finite_vector).is_finite(), "All components finite.");
	CHECK_FALSE_MESSAGE(Transform3D(finite_basis, nan_vector).is_finite(), "A NaN origin.");
	CHECK_FALSE_MESSAGE(Transform3D(nan_basis, finite_vector).is_finite(), "A NaN basis.");
	CHECK_FALSE_MESSAGE(Transform3D(nan_basis, nan_vector).is_finite(), "A NaN basis and origin.");
}

TEST_CASE("[Transform3D] A global rotation turns the origin too") {
	Transform3D start;
	start.origin = Vector3(0, 0, 1);

	const Transform3D rotated = start.rotated(Vector3(0, 1, 0), Math::PI);
	const Transform3D expected = make_half_turn_about_y(Vector3(0, 0, -1));
	CHECK_MESSAGE(rotated.is_equal_approx(expected), vformat("Got %s, expected %s.", String(rotated), String(expected)));
}

TEST_CASE("[Transform3D] A local rotation keeps the origin") {
	Transform3D start;
	start.origin = Vector3(1, 2, 3);

	const Transform3D rotated = start.rotated_local(Vector3(0, 1, 0), Math::PI);
	const Transform3D expected = make_half_turn_about_y(Vector3(1, 2, 3));
	CHECK_MESSAGE(rotated.is_equal_approx(expected), vformat("Got %s, expected %s.", String(rotated), String(expected)));
}

} // namespace TestTransform3D

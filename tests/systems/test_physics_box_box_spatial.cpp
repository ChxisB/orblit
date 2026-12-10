/**************************************************************************/
/*  test_physics_box_box_spatial.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_box_box_spatial)

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "modules/physics/physics_spatial/box_box_spatial.h"

namespace TestPhysicsBoxBox3D {

constexpr real_t MARGIN = 0.02;
const Vector3 HALF(0.5, 0.5, 0.5);

OrblitBoxBox3D::Manifold collide(const Transform3D &in_A, const Transform3D &in_B, uint8_t &out_axis) {
	OrblitBoxBox3D::Manifold manifold;
	OrblitBoxBox3D::collide(OrblitBoxBox3D::Box(in_A, HALF), OrblitBoxBox3D::Box(in_B, HALF), MARGIN, out_axis, manifold);
	return manifold;
}

TEST_CASE("[PhysicsSystem3D] A box resting on a box touches at four corners") {
	uint8_t axis = 0;
	const OrblitBoxBox3D::Manifold manifold = collide(Transform3D(), Transform3D(Basis(), Vector3(0, 0.99, 0)), axis);
	CHECK(manifold.touching);
	REQUIRE(manifold.count == 4);
	CHECK(manifold.normal.is_equal_approx(Vector3(0, 1, 0)));
	for (int i = 0; i < manifold.count; i++) {
		CHECK(manifold.depth[i] == doctest::Approx(0.01));
		CHECK(manifold.on_A[i].y == doctest::Approx(0.5));
		CHECK(manifold.on_B[i].y == doctest::Approx(0.49));
	}
}

TEST_CASE("[PhysicsSystem3D] A box just above another gets points that keep the gap") {
	uint8_t axis = 0;
	const OrblitBoxBox3D::Manifold manifold = collide(Transform3D(), Transform3D(Basis(), Vector3(0.3, 1.01, 0)), axis);
	CHECK(manifold.touching);
	REQUIRE(manifold.count == 4);
	for (int i = 0; i < manifold.count; i++) {
		CHECK(manifold.depth[i] == doctest::Approx(-0.01));
		CHECK(manifold.on_B[i].x >= doctest::Approx(-0.2));
		CHECK(manifold.on_B[i].x <= doctest::Approx(0.5));
	}
}

TEST_CASE("[PhysicsSystem3D] Boxes apart past the margin keep the axis that parts them") {
	uint8_t axis = 0;
	const Transform3D B(Basis(), Vector3(0, 0, 1.2));
	const OrblitBoxBox3D::Manifold manifold = collide(Transform3D(), B, axis);
	CHECK_FALSE(manifold.touching);
	CHECK(manifold.count == 0);
	CHECK(axis == 2);
	CHECK_FALSE(collide(Transform3D(), B, axis).touching);
	CHECK(axis == 2);
}

TEST_CASE("[PhysicsSystem3D] Crossed edges touch at one point") {
	uint8_t axis = 0;
	// A stands on an edge along z, B hangs from an edge along x. The edges cross 0.01 deep.
	const Transform3D A(Basis(Vector3(0, 0, 1), Math::PI / 4), Vector3());
	const Transform3D B(Basis(Vector3(1, 0, 0), Math::PI / 4), Vector3(0, Math::SQRT2 - 0.01, 0));
	const OrblitBoxBox3D::Manifold manifold = collide(A, B, axis);
	CHECK(manifold.touching);
	REQUIRE(manifold.count == 1);
	CHECK(manifold.normal.is_equal_approx(Vector3(0, 1, 0)));
	CHECK(manifold.depth[0] == doctest::Approx(0.01));
	CHECK(manifold.on_A[0].is_equal_approx(Vector3(0, Math::SQRT12, 0)));
}

TEST_CASE("[PhysicsSystem3D] A sheared box is not a box") {
	const Basis sheared(Vector3(1, 0, 0), Vector3(0.5, 1, 0), Vector3(0, 0, 1));
	CHECK_FALSE(OrblitBoxBox3D::Box(Transform3D(sheared, Vector3()), HALF).is_orthogonal());
	CHECK(OrblitBoxBox3D::Box(Transform3D(Basis().scaled(Vector3(2, 1, 3)), Vector3()), HALF).is_orthogonal());
}

} // namespace TestPhysicsBoxBox3D

#endif // MODULE_PHYSICS_SPATIAL_ENABLED

/**************************************************************************/
/*  test_entity_drop_rules.cpp                                            */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_entity_drop_rules)

#ifdef TOOLS_ENABLED

#include "editor/scene/spatial/entity_spatial_drop_rules.h"

namespace TestEntityDropRules {

using namespace EntityDropRules;

TEST_CASE("[Editor] The surface basis has the normal as its X axis and stays orthonormal") {
	const Vector3 normal = Vector3(1, 2, 3).normalized();
	const Basis basis = get_surface_basis(normal);
	CHECK(basis.get_column(0).is_equal_approx(normal));
	CHECK(basis.get_column(0).dot(basis.get_column(1)) == doctest::Approx(0.0).epsilon(1e-5));
	CHECK(basis.get_column(1).length() == doctest::Approx(1.0));
	CHECK(basis.get_column(2).length() == doctest::Approx(1.0));
}

TEST_CASE("[Editor] The surface basis of a flat floor keeps Y near the world up direction when it can") {
	const Basis wall = get_surface_basis(Vector3(1, 0, 0));
	CHECK(wall.get_column(1).is_equal_approx(Vector3(0, 1, 0)));

	// Up and normal are parallel, so the Z axis of the world takes over.
	const Basis floor = get_surface_basis(Vector3(0, 1, 0));
	CHECK(floor.get_column(1).is_equal_approx(Vector3(0, 0, 1)));
}

TEST_CASE("[Editor] An air drop lands on the ground plane in reach") {
	AirParams params;
	params.ray_origin = Vector3(0, 10, 0);
	params.ray_direction = Vector3(0, -1, 0);
	CHECK(get_air_position(params).is_equal_approx(Vector3(0, 0, 0)));
}

TEST_CASE("[Editor] An air drop far from the ground goes to a plane before the camera") {
	AirParams params;
	params.ray_origin = Vector3(0, 100, 0);
	params.ray_direction = Vector3(0, -1, 0);
	CHECK(get_air_position(params).is_equal_approx(Vector3(0, 95, 0)));

	// A ray that looks up never meets the ground. It still meets the plane that faces it.
	params.ray_direction = Vector3(0, 1, 0);
	CHECK(get_air_position(params).is_equal_approx(Vector3(0, 105, 0)));
}

TEST_CASE("[Editor] An orthogonal view reaches the ground at any distance") {
	AirParams params;
	params.orthogonal = true;
	params.ray_origin = Vector3(0, 500, 0);
	params.ray_direction = Vector3(0, -1, 0);
	CHECK(get_air_position(params).is_equal_approx(Vector3(0, 0, 0)));
}

TEST_CASE("[Editor] A child placement moves with the parent") {
	const Transform3D parent(Basis(), Vector3(10, 0, 0));
	const Transform3D local(Basis(), Vector3(0, 1, 0));

	const Transform3D placed = get_child_placement(parent, local, Vector3(12, 0, 0), false);
	CHECK(placed.origin.is_equal_approx(Vector3(2, 1, 0)));

	// A top level node is not placed in the parent. The drop position only moves it.
	const Transform3D top_level = get_child_placement(parent, local, Vector3(12, 0, 0), true);
	CHECK(top_level.origin.is_equal_approx(Vector3(12, 1, 0)));
}

TEST_CASE("[Editor] A child placement undoes the rotation of the parent") {
	const Transform3D parent(Basis(Vector3(0, 1, 0), Math::PI / 2), Vector3());
	const Transform3D placed = get_child_placement(parent, Transform3D(), Vector3(1, 0, 0), false);
	CHECK(parent.xform(placed.origin).is_equal_approx(Vector3(1, 0, 0)));
	CHECK((parent.basis * placed.basis).is_equal_approx(Basis()));
}

TEST_CASE("[Editor] The drop parent follows the keys held") {
	CHECK(choose_parent(true, false, false) == ParentChoice::ROOT);
	CHECK(choose_parent(true, true, false) == ParentChoice::ROOT);
	CHECK(choose_parent(false, true, false) == ParentChoice::SELECTED);
	CHECK(choose_parent(false, true, true) == ParentChoice::SELECTED);
	CHECK(choose_parent(false, false, false) == ParentChoice::SELECTED_PARENT);
	CHECK(choose_parent(false, false, true) == ParentChoice::ROOT);
}

} //namespace TestEntityDropRules

#endif // TOOLS_ENABLED

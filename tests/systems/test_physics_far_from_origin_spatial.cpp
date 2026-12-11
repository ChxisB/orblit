/**************************************************************************/
/*  test_physics_far_from_origin_spatial.cpp                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_far_from_origin_spatial)

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "modules/physics/physics_spatial/collision_solver_spatial.h"
#include "modules/physics/physics_spatial/shape_spatial.h"

namespace TestPhysicsFarFromOrigin3D {

// A bar runs past one corner of a unit box, square to the diagonal through that corner.
const Vector3 CORNER(0.5, 0.5, 0.5);
const Vector3 OUT = Vector3(1, 1, 1).normalized();
const Vector3 ALONG = Vector3(1, -1, 0).normalized();
const Vector3 ACROSS = ALONG.cross(OUT);

struct Contacts {
	int count = 0;
	Vector3 point_a;
	Vector3 point_b;
};

static void keep_contact(const Vector3 &in_point_a, int, const Vector3 &in_point_b, int, const Vector3 &, void *io_contacts) {
	Contacts &contacts = *static_cast<Contacts *>(io_contacts);
	contacts.count++;
	contacts.point_a = in_point_a;
	contacts.point_b = in_point_b;
}

// The bar reaches 0.05 into the box, or into its margin, wherever the pair is.
static void check_contact(const OrblitShape3D &in_box, const OrblitShape3D &in_bar, const Transform3D &in_bar_xform, real_t in_margin) {
	for (const Vector3 &offset : { Vector3(), Vector3(40, -70, 90) }) {
		CAPTURE(offset);
		Contacts contacts;
		Transform3D bar_xform = in_bar_xform;
		bar_xform.origin += offset;
		OrblitCollisionSolver3D::solve_static(&in_box, Transform3D(Basis(), offset), &in_bar, bar_xform, keep_contact, &contacts, nullptr, in_margin, in_margin);

		REQUIRE(contacts.count > 0);
		const Vector3 depth = contacts.point_a - contacts.point_b;
		CHECK(depth.length() == doctest::Approx(0.05).epsilon(0.05));
		CHECK(Math::abs(depth.normalized().dot(OUT)) == doctest::Approx(1.0).epsilon(0.001));
	}
}

static Dictionary round_bar() {
	Dictionary data;
	data["radius"] = 0.2;
	data["height"] = 2.0;
	return data;
}

TEST_CASE("[PhysicsSystem3D] A capsule or a cylinder meets a box corner the same way far from the origin") {
	OrblitBoxShape3D box;
	box.set_data(Vector3(0.5, 0.5, 0.5));
	OrblitCapsuleShape3D capsule;
	capsule.set_data(round_bar());
	OrblitCylinderShape3D cylinder;
	cylinder.set_data(round_bar());

	// Round shapes stand along their Y axis.
	const Transform3D xform(Basis(OUT.cross(ALONG).normalized(), ALONG, OUT), CORNER + OUT * 0.15);

	SUBCASE("Capsule") {
		check_contact(box, capsule, xform, 0);
	}
	SUBCASE("Cylinder") {
		check_contact(box, cylinder, xform, 0);
	}
}

TEST_CASE("[PhysicsSystem3D] A rounded hull edge meets a hull corner the same way far from the origin") {
	Vector<Vector3> cube;
	Vector<Vector3> thin;
	for (int i = 0; i < 8; i++) {
		const Vector3 sign((i & 1) ? 1 : -1, (i & 2) ? 1 : -1, (i & 4) ? 1 : -1);
		cube.push_back(sign * 0.5);
		thin.push_back(sign * Vector3(1.0, 0.05, 0.05));
	}
	OrblitConvexPolygonShape3D box;
	box.set_data(cube);
	OrblitConvexPolygonShape3D bar;
	bar.set_data(thin);

	// Turned an eighth about its length, so that one long edge faces the corner.
	const Basis turned(ALONG, (OUT + ACROSS).normalized(), (ACROSS - OUT).normalized());
	const real_t edge_height = 0.05 * Math::sqrt(2.0);
	check_contact(box, bar, Transform3D(turned, CORNER + OUT * (0.15 + edge_height)), 0.1);
}

} // namespace TestPhysicsFarFromOrigin3D

#endif // MODULE_PHYSICS_SPATIAL_ENABLED

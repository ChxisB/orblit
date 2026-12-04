/**************************************************************************/
/*  test_geometry_spatial.cpp                                             */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_geometry_spatial)

#include "core/math/geometry_spatial.h"

namespace TestGeometry3D {

void expect_point(const Vector3 &in_actual, const Vector3 &in_expected, const String &in_label) {
	CHECK_MESSAGE(in_actual.is_equal_approx(in_expected), vformat("%s: got %s, expected %s.", in_label, String(in_actual), String(in_expected)));
}

String describe_segment(const Vector3 &in_from, const Vector3 &in_to) {
	return vformat("segment %s to %s", String(in_from), String(in_to));
}

// The triangle most intersection tests below use. It lies flat in the z = 0 plane.
constexpr Vector3 kTriangleA(-3, 0, 0);
constexpr Vector3 kTriangleB(0, 3, 0);
constexpr Vector3 kTriangleC(3, 0, 0);

TEST_CASE("[Geometry3D] Closest points between two segments") {
	Vector3 on_first, on_second;
	Geometry3D::get_closest_points_between_segments(Vector3(1, -1, 1), Vector3(1, 1, -1), Vector3(-1, -2, -1), Vector3(-1, 1, 1), on_first, on_second);
	expect_point(on_first, Vector3(1, -0.2, 0.2), "point on the first segment");
	expect_point(on_second, Vector3(-1, -0.2, 0.2), "point on the second segment");
}

TEST_CASE("[Geometry3D] Closest distance between two segments") {
	// Two parallel segments, two units apart.
	const real_t distance = Geometry3D::get_closest_distance_between_segments(Vector3(1, -2, 0), Vector3(1, 2, 0), Vector3(-1, 2, 0), Vector3(-1, -2, 0));
	CHECK_MESSAGE(distance == 2.0f, vformat("Distance is %s.", distance));
}

TEST_CASE("[Geometry3D] Box planes") {
	const Vector3 extents(5, 5, 20);
	const Vector<Plane> box = Geometry3D::build_box_planes(extents);
	REQUIRE_MESSAGE(box.size() == 6, "A box has six faces.");

	// Each axis gets a plane facing along it, then one facing against it.
	for (int axis = 0; axis < 3; axis++) {
		Vector3 facing_along;
		facing_along[axis] = 1;
		CHECK_MESSAGE(box[2 * axis].normal == facing_along, vformat("Axis %d, positive face has normal %s.", axis, String(box[2 * axis].normal)));
		CHECK_MESSAGE(box[2 * axis].d == extents[axis], vformat("Axis %d, positive face is %s from the center.", axis, box[2 * axis].d));
		CHECK_MESSAGE(box[2 * axis + 1].normal == -facing_along, vformat("Axis %d, negative face has normal %s.", axis, String(box[2 * axis + 1].normal)));
		CHECK_MESSAGE(box[2 * axis + 1].d == extents[axis], vformat("Axis %d, negative face is %s from the center.", axis, box[2 * axis + 1].d));
	}
}

TEST_CASE("[Geometry3D] Number of planes in generated shapes") {
	CHECK_MESSAGE(Geometry3D::build_capsule_planes(10, 20, 6, 10).size() == 126, "Capsule with 6 sides and 10 latitudes.");
	// One plane for each side plus one for each cap.
	CHECK_MESSAGE(Geometry3D::build_cylinder_planes(3.0f, 10.0f, 10).size() == 12, "Cylinder with 10 sides.");
	CHECK_MESSAGE(Geometry3D::build_sphere_planes(10.0f, 10, 3).size() == 63, "Sphere with 10 latitudes and 3 longitudes.");
}

TEST_CASE("[Geometry3D] Clipping a polygon") {
	const Vector<Plane> box_planes = Geometry3D::build_box_planes(Vector3(5, 10, 5));
	const Vector<Vector3> box = Geometry3D::compute_convex_mesh_points(&box_planes[0], box_planes.size());

	CHECK_MESSAGE(Geometry3D::clip_polygon(box, Plane()) == box, "A plane with no normal leaves the polygon whole.");
	CHECK_MESSAGE(Geometry3D::clip_polygon(box, Plane(Vector3(0, 1, 0), Vector3(0, 3, 0))) != box, "A plane through the box cuts it.");
}

TEST_CASE("[Geometry3D] Corner points of a convex shape") {
	// The corners come out in this order: x changes fastest, then y, then z.
	const Vector<Vector3> cube = {
		Vector3(-5, -5, -5),
		Vector3(5, -5, -5),
		Vector3(-5, 5, -5),
		Vector3(5, 5, -5),
		Vector3(-5, -5, 5),
		Vector3(5, -5, 5),
		Vector3(-5, 5, 5),
		Vector3(5, 5, 5),
	};
	const Vector<Plane> box_planes = Geometry3D::build_box_planes(Vector3(5, 5, 5));
	CHECK(Geometry3D::compute_convex_mesh_points(&box_planes[0], box_planes.size()) == cube);
}

TEST_CASE("[Geometry3D] Closest point on a segment") {
	const Vector3 closest = Geometry3D::get_closest_point_to_segment(Vector3(2, 1, 4), Vector3(1, 1, 1), Vector3(5, 5, 5));
	expect_point(closest, Vector3(2.33333, 2.33333, 2.33333), "closest point");
}

TEST_CASE("[Geometry3D] Plane and box overlap") {
	struct Row {
		Vector3 normal;
		real_t distance;
		bool expected;
	};
	const Row rows[] = {
		{ Vector3(3, 4, 2), 5.0f, true },
		{ Vector3(0, 1, 0), -10.0f, false },
		{ Vector3(1, 0, 0), -6.0f, false },
	};

	// The box is centered on the origin with a half size of 5 in every direction.
	for (const Row &row : rows) {
		CHECK_MESSAGE(Geometry3D::planeBoxOverlap(row.normal, row.distance, Vector3(5, 5, 5)) == row.expected, vformat("Normal %s, distance %s.", String(row.normal), row.distance));
	}
}

TEST_CASE("[Geometry3D] Point in a projected triangle") {
	// The corner point counts as inside.
	const Vector3 corner_a(3, 0, 0);
	const Vector3 corner_b(0, 3, 0);
	const Vector3 corner_c(-3, 0, 0);
	struct Row {
		Vector3 point;
		bool expected;
	};
	const Row rows[] = {
		{ Vector3(1, 1, 0), true },
		{ Vector3(5, 1, 0), false },
		{ Vector3(3, 0, 0), true },
	};

	for (const Row &row : rows) {
		CHECK_MESSAGE(Geometry3D::point_in_projected_triangle(row.point, corner_a, corner_b, corner_c) == row.expected, vformat("Point %s.", String(row.point)));
	}
}

TEST_CASE("[Geometry3D] Ray against a triangle") {
	struct Row {
		Vector3 from;
		Vector3 direction;
		bool expected;
		const char *why;
	};
	const Row rows[] = {
		{ Vector3(0, 1, 1), Vector3(0, 0, -10), true, "Aimed at the triangle." },
		{ Vector3(5, 10, 1), Vector3(0, 0, -10), false, "Starts beside the triangle." },
		{ Vector3(0, 1, 1), Vector3(0, 0, 10), false, "Aimed away from the triangle." },
	};

	Vector3 hit;
	for (const Row &row : rows) {
		CHECK_MESSAGE(Geometry3D::ray_intersects_triangle(row.from, row.direction, kTriangleB, kTriangleA, kTriangleC, &hit) == row.expected, row.why);
	}
}

TEST_CASE("[Geometry3D] Segment against a convex shape") {
	struct Row {
		Vector3 from;
		Vector3 to;
		bool expected;
	};
	const Row rows[] = {
		{ Vector3(10, 10, 10), Vector3(0, 0, 0), true },
		{ Vector3(10, 10, 10), Vector3(5, 5, 5), true },
		{ Vector3(10, 10, 10), Vector3(6, 5, 5), false },
		{ Vector3(10, 10, 0), Vector3(10, 0, 0), false },
	};

	// The shape is a box with a half size of 5. The segment ending at its corner touches it.
	const Vector<Plane> box_planes = Geometry3D::build_box_planes(Vector3(5, 5, 5));
	Vector3 hit, normal;
	for (const Row &row : rows) {
		CHECK_MESSAGE(Geometry3D::segment_intersects_convex(row.from, row.to, &box_planes[0], box_planes.size(), &hit, &normal) == row.expected, describe_segment(row.from, row.to));
	}
}

TEST_CASE("[Geometry3D] Segment against a cylinder") {
	struct Row {
		Vector3 from;
		Vector3 to;
		bool expected;
	};
	const Row rows[] = {
		{ Vector3(10, 10, 10), Vector3(0, 0, 0), true },
		{ Vector3(10, 10, 10), Vector3(6, 6, 6), false },
	};

	// The cylinder is 5 high with a radius of 5.
	Vector3 hit, normal;
	for (const Row &row : rows) {
		CHECK_MESSAGE(Geometry3D::segment_intersects_cylinder(row.from, row.to, 5, 5, &hit, &normal) == row.expected, describe_segment(row.from, row.to));
	}
}

TEST_CASE("[Geometry3D] Segment against a sphere") {
	struct Row {
		Vector3 from;
		Vector3 to;
		bool expected;
	};
	const Row rows[] = {
		{ Vector3(10, 10, 10), Vector3(0, 0, 0), true },
		{ Vector3(10, 10, 10), Vector3(0, 0, 2.5), true },
		{ Vector3(10, 10, 10), Vector3(5, 5, 5), false },
	};

	// The sphere sits at the origin with a radius of 5.
	Vector3 hit, normal;
	for (const Row &row : rows) {
		CHECK_MESSAGE(Geometry3D::segment_intersects_sphere(row.from, row.to, Vector3(), 5, &hit, &normal) == row.expected, describe_segment(row.from, row.to));
	}
}

TEST_CASE("[Geometry3D] Segment against a triangle") {
	struct Row {
		Vector3 from;
		Vector3 to;
		bool expected;
	};
	const Row rows[] = {
		{ Vector3(1, 1, 1), Vector3(-1, -1, -1), true },
		{ Vector3(1, 1, 1), Vector3(3, 0, 0), true },
		{ Vector3(1, 1, 1), Vector3(10, -1, -1), false },
	};

	Vector3 hit;
	for (const Row &row : rows) {
		CHECK_MESSAGE(Geometry3D::segment_intersects_triangle(row.from, row.to, kTriangleA, kTriangleB, kTriangleC, &hit) == row.expected, describe_segment(row.from, row.to));
	}
}

TEST_CASE("[Geometry3D] Triangle and box overlap") {
	// The box is given by its center and half size.
	const Vector3 near_box[3] = { Vector3(3, 2, 3), Vector3(2, 2, 1), Vector3(2, 1, 1) };
	CHECK_MESSAGE(Geometry3D::triangle_box_overlap(Vector3(0, 0, 0), Vector3(5, 5, 5), near_box), "A triangle inside the box overlaps it.");

	const Vector3 far_away[3] = { Vector3(100, 100, 100), Vector3(-100, -100, -100), Vector3(10, 10, 10) };
	CHECK_MESSAGE(!Geometry3D::triangle_box_overlap(Vector3(1000, 1000, 1000), Vector3(1, 1, 1), far_away), "A box a long way off does not overlap.");
}

TEST_CASE("[Geometry3D] Triangle and sphere overlap") {
	struct Row {
		Vector3 normal;
		Vector3 sphere_center;
		bool expected;
	};
	const Row rows[] = {
		{ Vector3(0, -1, 0), Vector3(0, 0, 0), true },
		{ Vector3(0, 1, 0), Vector3(0, 0, 0), true },
		{ Vector3(0, 1, 0), Vector3(20, 0, 0), false },
	};

	// The sphere has a radius of 5.
	Vector3 on_triangle, on_sphere;
	for (const Row &row : rows) {
		CHECK_MESSAGE(Geometry3D::triangle_sphere_intersection_test(kTriangleC, kTriangleA, kTriangleB, row.normal, row.sphere_center, 5, on_triangle, on_sphere) == row.expected, vformat("Normal %s, sphere at %s.", String(row.normal), String(row.sphere_center)));
	}
}

} // namespace TestGeometry3D

/**************************************************************************/
/*  test_plane.cpp                                                        */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_plane)

#include "core/math/plane.h"

namespace TestPlane {

void expect_plane(const Plane &in_actual, const Plane &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual.is_equal_approx(in_expected), vformat("%s: got %s, expected %s.", in_label, String(in_actual), String(in_expected)));
}

void expect_point(const Vector3 &in_actual, const Vector3 &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual.is_equal_approx(in_expected), vformat("%s: got %s, expected %s.", in_label, String(in_actual), String(in_expected)));
}

// The plane 32x + 22y + 16z = 3 has a normal of length 42, so its unit form divides every term by 42.
constexpr Plane kSlanted(32, 22, 16, 3);
constexpr Plane kSlantedUnit(32.0 / 42, 22.0 / 42, 16.0 / 42, 3.0 / 42);

TEST_CASE("[Plane] Every constructor gives the same plane") {
	constexpr Plane from_vector(Vector3(32, 22, 16), 3);
	constexpr Plane copy(kSlanted);

	static_assert(kSlanted == from_vector, "Components and a normal vector must describe the same plane.");
	static_assert(kSlanted == copy, "A copy must equal its source.");
}

TEST_CASE("[Plane] Normal and normalized copy") {
	expect_point(kSlanted.get_normal(), Vector3(32, 22, 16), "get_normal");
	expect_plane(kSlanted.normalized(), kSlantedUnit, "normalized");
}

TEST_CASE("[Plane] Setting the normal and normalizing in place") {
	Plane plane = kSlanted;
	plane.set_normal(Vector3(4, 2, 3));
	expect_plane(plane, Plane(4, 2, 3, 3), "set_normal keeps the distance");

	plane = kSlanted;
	plane.normalize();
	expect_plane(plane, kSlantedUnit, "normalize");
}

TEST_CASE("[Plane] Center, side and perpendicular") {
	constexpr Plane facing_up(0, 1, 0, 4);

	expect_point(kSlanted.get_center(), Vector3(32 * 3, 22 * 3, 16 * 3), "center is normal times distance");
	CHECK_MESSAGE(facing_up.is_point_over(Vector3(0, 5, 0)), "A point above the plane lies on the side the normal faces.");
	CHECK_MESSAGE(facing_up.distance_to(Vector3(0, 5, 0)) == doctest::Approx(1), "The point is one unit above the plane.");
	expect_point(facing_up.get_any_perpendicular_normal(), Vector3(1, 0, 0), "perpendicular to an up normal");
}

TEST_CASE("[Plane] Points on the axis planes") {
	// Each plane passes through the origin. Its own axis point lies off the plane, the other two lie on it.
	struct Row {
		Plane plane;
		Vector3 on_first;
		Vector3 on_second;
	};

	const Row rows[] = {
		{ Plane(1, 0, 0, 0), Vector3(0, 10, 0), Vector3(0, 0, 10) },
		{ Plane(0, 1, 0, 0), Vector3(10, 0, 0), Vector3(0, 0, 10) },
		{ Plane(0, 0, 1, 0), Vector3(0, 10, 0), Vector3(10, 0, 0) },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(row.plane.has_point(row.on_first), vformat("%s must contain %s.", String(row.plane), String(row.on_first)));
		CHECK_MESSAGE(row.plane.has_point(row.on_second), vformat("%s must contain %s.", String(row.plane), String(row.on_second)));
	}

	// An offset plane x = 1 contains every point with x = 1.
	CHECK_MESSAGE(Plane(1, 0, 0, 1).has_point(Vector3(1, 10, 0)), "The offset plane must contain a point at x = 1.");
}

TEST_CASE("[Plane] Intersections") {
	constexpr Plane x_is_1(1, 0, 0, 1);
	constexpr Plane y_is_2(0, 1, 0, 2);
	constexpr Plane z_is_3(0, 0, 1, 3);
	Vector3 hit;

	CHECK_MESSAGE(x_is_1.intersect_3(y_is_2, z_is_3, &hit), "Three perpendicular planes meet at one point.");
	expect_point(hit, Vector3(1, 2, 3), "three plane meeting point");

	CHECK_MESSAGE(x_is_1.intersects_ray(Vector3(0, 1, 1), Vector3(2, 0, 0), &hit), "A ray pointing at the plane must hit it.");
	expect_point(hit, Vector3(1, 1, 1), "ray hit");

	CHECK_MESSAGE(x_is_1.intersects_segment(Vector3(0, 1, 1), Vector3(2, 1, 1), &hit), "A segment crossing the plane must hit it.");
	expect_point(hit, Vector3(1, 1, 1), "segment hit");
}

TEST_CASE("[Plane] A single non finite component makes the plane non finite") {
	constexpr Vector3 normal(0, 1, 2);
	constexpr Vector3 not_a_number(Math::NaN, Math::NaN, Math::NaN);
	constexpr real_t distance = 0;
	constexpr real_t bad_distance = Math::NaN;

	CHECK_MESSAGE(Plane(normal, distance).is_finite(), "A plane with only finite components is finite.");
	CHECK_FALSE_MESSAGE(Plane(normal, bad_distance).is_finite(), "A bad distance makes the plane non finite.");
	CHECK_FALSE_MESSAGE(Plane(not_a_number, distance).is_finite(), "A bad normal makes the plane non finite.");
	CHECK_FALSE_MESSAGE(Plane(not_a_number, bad_distance).is_finite(), "A bad normal and distance make the plane non finite.");
}

} // namespace TestPlane

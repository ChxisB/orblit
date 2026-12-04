/**************************************************************************/
/*  test_aabb.cpp                                                         */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_aabb)

#include "core/math/aabb.h"

namespace TestAABB {

// The helpers print both boxes when a check fails, so a failure shows the numbers and not only the label.
void expect_box_near(const AABB &in_actual, const AABB &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual.is_equal_approx(in_expected), vformat("%s: got %s, expected %s", in_label, String(in_actual), String(in_expected)));
}

void expect_point_near(const Vector3 &in_actual, const Vector3 &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual.is_equal_approx(in_expected), vformat("%s: got %s, expected %s", in_label, String(in_actual), String(in_expected)));
}

void expect_point_exact(const Vector3 &in_actual, const Vector3 &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual == in_expected, vformat("%s: got %s, expected %s", in_label, String(in_actual), String(in_expected)));
}

// Most cases use this box. It reaches from (-1.5, 2, -2.5) to (2.5, 7, 3.5).
constexpr AABB kBox(Vector3(-1.5, 2, -2.5), Vector3(4, 5, 6));

TEST_CASE("[AABB] A copy equals the original") {
	constexpr AABB copy = AABB(kBox);
	CHECK(kBox == copy);
}

TEST_CASE("[AABB] Text form lists position and size") {
	CHECK(String(kBox) == "[P: (-1.5, 2.0, -2.5), S: (4.0, 5.0, 6.0)]");
}

TEST_CASE("[AABB] Getters") {
	expect_point_near(kBox.get_position(), Vector3(-1.5, 2, -2.5), "position");
	expect_point_near(kBox.get_size(), Vector3(4, 5, 6), "size");
	expect_point_near(kBox.get_end(), Vector3(2.5, 7, 3.5), "end");
	expect_point_near(kBox.get_center(), Vector3(0.5, 4.5, 0.5), "center");
}

TEST_CASE("[AABB] Setters") {
	AABB box = kBox;
	box.set_end(Vector3(100, 0, 100));
	expect_box_near(box, AABB(Vector3(-1.5, 2, -2.5), Vector3(101.5, -2, 102.5)), "set_end keeps the position and changes the size");

	box = kBox;
	box.set_position(Vector3(-1000, -2000, -3000));
	expect_box_near(box, AABB(Vector3(-1000, -2000, -3000), Vector3(4, 5, 6)), "set_position keeps the size");

	box = kBox;
	box.set_size(Vector3(0, 0, -50));
	expect_box_near(box, AABB(Vector3(-1.5, 2, -2.5), Vector3(0, 0, -50)), "set_size keeps the position");
}

TEST_CASE("[AABB] Volume follows the sign of the size") {
	struct Row {
		Vector3 size;
		real_t volume;
	};

	// Every negative component flips the sign of the volume.
	const Row rows[] = {
		{ Vector3(4, 5, 6), 120 },
		{ Vector3(-4, 5, 6), -120 },
		{ Vector3(-4, -5, 6), 120 },
		{ Vector3(-4, -5, -6), -120 },
	};
	for (const Row &row : rows) {
		const AABB box(kBox.position, row.size);
		CHECK_MESSAGE(box.get_volume() == doctest::Approx(row.volume), vformat("Volume of a box of size %s.", String(row.size)));
	}

	CHECK(kBox.has_volume());
	CHECK_FALSE_MESSAGE(AABB(kBox.position, Vector3(4, 0, 6)).has_volume(), "A flat box has no volume.");
	CHECK_FALSE_MESSAGE(AABB().has_volume(), "An empty box has no volume.");
}

TEST_CASE("[AABB] A box has a surface unless it is empty") {
	CHECK_MESSAGE(kBox.has_surface(), "A box with volume has a surface.");
	CHECK_MESSAGE(AABB(kBox.position, Vector3(4, 0, 6)).has_surface(), "A flat box has a surface.");
	CHECK_MESSAGE(AABB(kBox.position, Vector3(4, 0, 0)).has_surface(), "A line has a surface.");
	CHECK_FALSE_MESSAGE(AABB().has_surface(), "An empty box has no surface.");
}

TEST_CASE("[AABB] Overlap with another box") {
	struct Row {
		AABB other;
		bool overlaps;
		AABB overlap;
		const char *label;
	};

	const Row rows[] = {
		{ AABB(Vector3(-1.5, 2, -2.5), Vector3(1, 1, 1)), true, AABB(Vector3(-1.5, 2, -2.5), Vector3(1, 1, 1)), "contained and touching a corner" },
		{ AABB(Vector3(0.5, 1.5, -2), Vector3(1, 1, 1)), true, AABB(Vector3(0.5, 2, -2), Vector3(1, 0.5, 1)), "sticking out below" },
		{ AABB(Vector3(10, -10, -10), Vector3(1, 1, 1)), false, AABB(), "far away" },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(kBox.intersects(row.other) == row.overlaps, vformat("intersects, other box %s.", row.label));
		expect_box_near(kBox.intersection(row.other), row.overlap, row.label);
	}
}

TEST_CASE("[AABB] Planes through the box") {
	CHECK(kBox.intersects_plane(Plane(Vector3(0, 1, 0), 4)));
	CHECK(kBox.intersects_plane(Plane(Vector3(0, -1, 0), -4)));
	CHECK_FALSE(kBox.intersects_plane(Plane(Vector3(0, 1, 0), 200)));
}

TEST_CASE("[AABB] Segments through the box") {
	struct Row {
		Vector3 from;
		Vector3 to;
		bool hits;
		const char *label;
	};

	const Row rows[] = {
		{ Vector3(1, 3, 0), Vector3(0, 3, 0), true, "inside" },
		{ Vector3(0, 3, 0), Vector3(0, -300, 0), true, "leaving through the floor" },
		{ Vector3(-50, 3, -50), Vector3(50, 3, 50), true, "crossing the middle" },
		{ Vector3(-50, 25, -50), Vector3(50, 25, 50), false, "passing above" },
		{ Vector3(0, 3, 0), Vector3(0, 3, 0), true, "a point inside" },
		{ Vector3(0, 300, 0), Vector3(0, 300, 0), false, "a point outside" },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(kBox.intersects_segment(row.from, row.to) == row.hits, vformat("Segment %s.", row.label));
	}
}

TEST_CASE("[AABB] Rays through the box") {
	struct Row {
		Vector3 origin;
		Vector3 direction;
		bool hits;
		const char *label;
	};

	const Row rows[] = {
		{ Vector3(-100, 3, 0), Vector3(1, 0, 0), true, "aimed at the box from outside" },
		{ Vector3(10, 10, 0), Vector3(0, 1, 0), false, "parallel to a face and outside" },
		{ Vector3(1, 1, 1), Vector3(0, 1, 0), true, "starting inside" },
		{ Vector3(-10, 0, 0), Vector3(-1, 0, 0), false, "pointing away" },
		{ Vector3(0, 0, 0), Vector3(1, 1, 1), true, "along a diagonal" },
		{ kBox.position, Vector3(-1, 0, 0), true, "starting on a corner" },
		{ Vector3(-1, 3, -2), Vector3(0, 0, 0), true, "without a direction, inside" },
		{ Vector3(-1000, 3, -2), Vector3(0, 0, 0), false, "without a direction, outside" },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(kBox.intersects_ray(row.origin, row.direction) == row.hits, vformat("Ray %s.", row.label));
	}
}

TEST_CASE("[AABB] The first hit of a ray") {
	struct Row {
		AABB box;
		Vector3 origin;
		Vector3 direction;
		bool starts_inside;
		Vector3 point;
		Vector3 normal;
		const char *label;
	};

	const AABB unit_box(Vector3(), Vector3(1, 1, 1));
	const AABB flat_box(Vector3(), Vector3(1, 0, 1));
	const Row rows[] = {
		{ unit_box, Vector3(0.5, 0, 0.5), Vector3(0, 1, 0), false, Vector3(0.5, 0, 0.5), Vector3(0, -1, 0), "on the bottom face going up" },
		{ unit_box, Vector3(0.5, 1, 0.5), Vector3(0, -1, 0), false, Vector3(0.5, 1, 0.5), Vector3(0, 1, 0), "on the top face going down" },
		{ unit_box, Vector3(0.5, 0.1, 0.5), Vector3(0, 1, 0), true, Vector3(0.5, 0, 0.5), Vector3(0, -1, 0), "inside, hit found by looking back" },
		{ flat_box, Vector3(0.5, 0, 0.5), Vector3(0, 1, 0), false, Vector3(0.5, 0, 0.5), Vector3(0, -1, 0), "in a flat box going up" },
		{ flat_box, Vector3(0.5, 0, 0.5), Vector3(0, -1, 0), false, Vector3(0.5, 0, 0.5), Vector3(0, 1, 0), "in a flat box going down" },
		{ flat_box, Vector3(0.5, -1, 0.5), Vector3(0, 1, 0), false, Vector3(0.5, 0, 0.5), Vector3(0, -1, 0), "below a flat box going up" },
	};
	for (const Row &row : rows) {
		bool inside = !row.starts_inside;
		Vector3 point;
		Vector3 normal;
		row.box.find_intersects_ray(row.origin, row.direction, inside, &point, &normal);
		CHECK_MESSAGE(inside == row.starts_inside, vformat("Inside flag, ray %s.", row.label));
		expect_point_near(point, row.point, row.label);
		expect_point_near(normal, row.normal, row.label);
	}
}

TEST_CASE("[AABB] Merging with another box") {
	struct Row {
		AABB other;
		AABB merged;
		const char *label;
	};

	const Row rows[] = {
		{ AABB(Vector3(-1.5, 2, -2.5), Vector3(1, 1, 1)), kBox, "contained box" },
		{ AABB(Vector3(0.5, 1.5, -2), Vector3(1, 1, 1)), AABB(Vector3(-1.5, 1.5, -2.5), Vector3(4, 5.5, 6)), "box sticking out below" },
		{ AABB(Vector3(10, -10, -10), Vector3(1, 1, 1)), AABB(Vector3(-1.5, -10, -10), Vector3(12.5, 17, 13.5)), "box far away" },
	};
	for (const Row &row : rows) {
		expect_box_near(kBox.merge(row.other), row.merged, row.label);
	}
}

TEST_CASE("[AABB] Enclosing another box") {
	struct Row {
		AABB other;
		bool enclosed;
		const char *label;
	};

	const Row rows[] = {
		{ kBox, true, "itself" },
		{ AABB(Vector3(-1.5, 2, -2.5), Vector3(1, 1, 1)), true, "a box in the near corner" },
		{ AABB(Vector3(1.5, 6, 2.5), Vector3(1, 1, 1)), true, "a box in the far corner" },
		{ AABB(Vector3(0.5, 1.5, -2), Vector3(1, 1, 1)), false, "a box sticking out below" },
		{ AABB(Vector3(10, -10, -10), Vector3(1, 1, 1)), false, "a box far away" },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(kBox.encloses(row.other) == row.enclosed, vformat("Encloses %s.", row.label));
	}
}

TEST_CASE("[AABB] Corners by index") {
	const Vector3 corners[8] = {
		Vector3(-1.5, 2, -2.5),
		Vector3(-1.5, 2, 3.5),
		Vector3(-1.5, 7, -2.5),
		Vector3(-1.5, 7, 3.5),
		Vector3(2.5, 2, -2.5),
		Vector3(2.5, 2, 3.5),
		Vector3(2.5, 7, -2.5),
		Vector3(2.5, 7, 3.5),
	};
	for (int index = 0; index < 8; index++) {
		expect_point_near(kBox.get_endpoint(index), corners[index], vformat("corner %d", index).utf8().get_data());
	}

	// An index outside 0 to 7 reports an error and gives the origin.
	MUTE_ERROR_PRINTING;
	expect_point_near(kBox.get_endpoint(8), Vector3(), "corner 8");
	expect_point_near(kBox.get_endpoint(-1), Vector3(), "corner -1");
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[AABB] Longest and shortest axis") {
	CHECK(kBox.get_longest_axis() == Vector3(0, 0, 1));
	CHECK(kBox.get_longest_axis_index() == Vector3::AXIS_Z);
	CHECK(kBox.get_longest_axis_size() == 6);

	CHECK(kBox.get_shortest_axis() == Vector3(1, 0, 0));
	CHECK(kBox.get_shortest_axis_index() == Vector3::AXIS_X);
	CHECK(kBox.get_shortest_axis_size() == 4);
}

TEST_CASE("[AABB] The support point is the corner that reaches furthest along a direction") {
	struct Row {
		Vector3 direction;
		Vector3 support;
	};

	const Row rows[] = {
		{ Vector3(1, 0, 0), Vector3(2.5, 2, -2.5) },
		{ Vector3(0.5, 1, 1), Vector3(2.5, 7, 3.5) },
		{ Vector3(0.5, 1, -400), Vector3(2.5, 7, -2.5) },
		{ Vector3(0, -1, 0), Vector3(-1.5, 2, -2.5) },
		{ Vector3(0, -0.1, 0), Vector3(-1.5, 2, -2.5) },
		{ Vector3(), Vector3(-1.5, 2, -2.5) },
	};
	for (const Row &row : rows) {
		expect_point_exact(kBox.get_support(row.direction), row.support, vformat("support along %s", String(row.direction)).utf8().get_data());
	}
}

TEST_CASE("[AABB] Growing and shrinking") {
	expect_box_near(kBox.grow(0.25), AABB(Vector3(-1.75, 1.75, -2.75), Vector3(4.5, 5.5, 6.5)), "grow by a quarter");
	expect_box_near(kBox.grow(-0.25), AABB(Vector3(-1.25, 2.25, -2.25), Vector3(3.5, 4.5, 5.5)), "shrink by a quarter");

	// Shrinking past the middle turns the size negative.
	expect_box_near(kBox.grow(-10), AABB(Vector3(8.5, 12, 7.5), Vector3(-16, -15, -14)), "shrink by ten");
}

TEST_CASE("[AABB] Points inside and on the faces") {
	struct Row {
		Vector3 point;
		bool inside;
		const char *label;
	};

	const Row rows[] = {
		{ Vector3(-1, 3, 0), true, "an inner point" },
		{ Vector3(2, 3, 0), true, "another inner point" },
		{ Vector3(-20, 0, 0), false, "a point far outside" },
		{ Vector3(-1.5, 3, 0), true, "on the near x face" },
		{ Vector3(2.5, 3, 0), true, "on the far x face" },
		{ Vector3(0, 2, 0), true, "on the near y face" },
		{ Vector3(0, 7, 0), true, "on the far y face" },
		{ Vector3(0, 3, -2.5), true, "on the near z face" },
		{ Vector3(0, 3, 3.5), true, "on the far z face" },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(kBox.has_point(row.point) == row.inside, vformat("Point %s.", row.label));
	}
}

TEST_CASE("[AABB] Expanding to reach a point") {
	struct Row {
		Vector3 point;
		AABB expanded;
		const char *label;
	};

	const Row rows[] = {
		{ Vector3(-1, 3, 0), kBox, "an inner point" },
		{ Vector3(2, 3, 0), kBox, "another inner point" },
		{ Vector3(-1.5, 3, 0), kBox, "a point on the negative edge" },
		{ Vector3(2.5, 3, 0), kBox, "a point on the positive edge" },
		{ Vector3(-20, 0, 0), AABB(Vector3(-20, 0, -2.5), Vector3(22.5, 7, 6)), "a point outside" },
	};
	for (const Row &row : rows) {
		expect_box_near(kBox.expand(row.point), row.expanded, row.label);
	}
}

TEST_CASE("[AABB] A box is finite only when position and size are") {
	constexpr Vector3 healthy(0, 1, 2);
	constexpr Vector3 broken(Math::NaN, Math::NaN, Math::NaN);

	CHECK(AABB(healthy, healthy).is_finite());
	CHECK_FALSE(AABB(broken, healthy).is_finite());
	CHECK_FALSE(AABB(healthy, broken).is_finite());
	CHECK_FALSE(AABB(broken, broken).is_finite());
}

} // namespace TestAABB

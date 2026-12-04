/**************************************************************************/
/*  test_rect2.cpp                                                        */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_rect2)

#include "core/math/rect2.h"
#include "core/math/rect2i.h"

namespace TestRect2 {

// The helpers print both rectangles when a check fails, so a failure shows the numbers and not only the label.
void expect_rect_near(const Rect2 &in_actual, const Rect2 &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual.is_equal_approx(in_expected), vformat("%s: got %s, expected %s", in_label, String(in_actual), String(in_expected)));
}

void expect_point_near(const Vector2 &in_actual, const Vector2 &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual.is_equal_approx(in_expected), vformat("%s: got %s, expected %s", in_label, String(in_actual), String(in_expected)));
}

// Most cases use this rectangle. It is a 1280 by 720 screen that sits 100 units below the origin.
constexpr Rect2 kScreen(0, 100, 1280, 720);

TEST_CASE("[Rect2] The same rectangle built in different ways is equal") {
	constexpr Rect2 from_vectors(Vector2(0, 100), Vector2(1280, 720));
	constexpr Rect2 copy(kScreen);
	const Rect2 from_integers(Rect2i(0, 100, 1280, 720));

	static_assert(kScreen == from_vectors, "Building from two vectors must match building from four numbers.");
	static_assert(kScreen == copy, "A copy must match the original.");
	CHECK(kScreen == from_integers);
}

TEST_CASE("[Rect2] Text form lists position and size") {
	// This also depends on the text form of Vector2.
	CHECK(String(kScreen) == "[P: (0.0, 100.0), S: (1280.0, 720.0)]");
}

TEST_CASE("[Rect2] Getters") {
	expect_point_near(kScreen.get_position(), Vector2(0, 100), "position");
	expect_point_near(kScreen.get_size(), Vector2(1280, 720), "size");
	expect_point_near(kScreen.get_end(), Vector2(1280, 820), "end");
	expect_point_near(kScreen.get_center(), Vector2(640, 460), "center");
	expect_point_near(Rect2(0, 100, 1281, 721).get_center(), Vector2(640.5, 460.5), "center of an odd size");
}

TEST_CASE("[Rect2] Setters") {
	Rect2 rect = kScreen;
	rect.set_end(Vector2(4000, 4000));
	expect_rect_near(rect, Rect2(0, 100, 4000, 3900), "set_end keeps the position and changes the size");

	rect = kScreen;
	rect.set_position(Vector2(4000, 4000));
	expect_rect_near(rect, Rect2(4000, 4000, 1280, 720), "set_position keeps the size");

	rect = kScreen;
	rect.set_size(Vector2(4000, 4000));
	expect_rect_near(rect, Rect2(0, 100, 4000, 4000), "set_size keeps the position");
}

TEST_CASE("[Rect2] The area follows the sign of the size") {
	struct Row {
		Rect2 rect;
		real_t area;
	};

	// A negative width or height flips the sign. Both negative flips it back.
	const Row rows[] = {
		{ Rect2(0, 100, 1280, 720), 921'600 },
		{ Rect2(0, 100, -1280, -720), 921'600 },
		{ Rect2(0, 100, 1280, -720), -921'600 },
		{ Rect2(0, 100, -1280, 720), -921'600 },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(row.rect.get_area() == doctest::Approx(row.area), vformat("Area of %s.", String(row.rect)));
	}
	CHECK(Math::is_zero_approx(Rect2(0, 100, 0, 720).get_area()));

	CHECK(kScreen.has_area());
	CHECK_FALSE_MESSAGE(Rect2(0, 100, 0, 500).has_area(), "No width means no area.");
	CHECK_FALSE_MESSAGE(Rect2(0, 100, 500, 0).has_area(), "No height means no area.");
	CHECK_FALSE_MESSAGE(Rect2(0, 100, 0, 0).has_area(), "No size means no area.");
}

TEST_CASE("[Rect2] Absolute form has a positive size") {
	expect_rect_near(Rect2(0, 100, 1280, 720).abs(), Rect2(0, 100, 1280, 720), "already positive");
	expect_rect_near(Rect2(0, -100, 1280, 720).abs(), Rect2(0, -100, 1280, 720), "negative position only");
	expect_rect_near(Rect2(0, -100, -1280, -720).abs(), Rect2(-1280, -820, 1280, 720), "both sizes negative");
	expect_rect_near(Rect2(0, 100, -1280, 720).abs(), Rect2(-1280, 100, 1280, 720), "only the width negative");
}

TEST_CASE("[Rect2] Overlap with another rectangle") {
	struct Row {
		Rect2 other;
		bool overlaps;
		Rect2 overlap;
		const char *label;
	};

	const Row rows[] = {
		{ Rect2(0, 300, 100, 100), true, Rect2(0, 300, 100, 100), "fully inside" },
		// The screen sits 100 units down, so the overlap is only 100 high.
		{ Rect2(1200, 700, 100, 100), true, Rect2(1200, 700, 80, 100), "sticking out on the right" },
		{ Rect2(-4000, -4000, 100, 100), false, Rect2(), "far away" },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(kScreen.intersects(row.other) == row.overlaps, vformat("intersects, other rectangle %s.", row.label));
		expect_rect_near(kScreen.intersection(row.other), row.overlap, row.label);
	}
}

// The transformed overlap is checked against a plain overlap with the transformed bounds in three ways.
// Same means the two agree. Differs means the transformed shape is smaller than its bounds. None skips the comparison.
enum class BoundsCompare {
	NONE,
	SAME,
	DIFFERS,
};

struct TransformedCase {
	Rect2 other;
	Rect2 expected;
	BoundsCompare compare;
};

template <size_t N>
void check_transformed_overlaps(const Transform2D &in_transform, const TransformedCase (&in_cases)[N]) {
	const Rect2 rect(0, 100, 400, 300);
	for (const TransformedCase &test : in_cases) {
		const Rect2 overlap = rect.intersection_transformed(in_transform, test.other);
		expect_rect_near(overlap, test.expected, "intersection_transformed");

		const Rect2 bounds_overlap = rect.intersection(in_transform.xform(test.other));
		if (test.compare == BoundsCompare::SAME) {
			expect_rect_near(overlap, bounds_overlap, "overlap with the transformed bounds");
		} else if (test.compare == BoundsCompare::DIFFERS) {
			CHECK_MESSAGE(!overlap.is_equal_approx(bounds_overlap), vformat("Overlap %s should differ from the bounds overlap.", String(overlap)));
		}
	}
}

TEST_CASE("[Rect2] Overlap with a translated rectangle") {
	const TransformedCase cases[] = {
		{ Rect2(0, 100, 100, 100), Rect2(100, 200, 100, 100), BoundsCompare::NONE },
		{ Rect2(250, 150, 100, 100), Rect2(350, 250, 50, 100), BoundsCompare::NONE },
		{ Rect2(350, 350, 100, 100), Rect2(), BoundsCompare::NONE },
		{ Rect2(-150, -50, 500, 400), Rect2(0, 100, 400, 300), BoundsCompare::SAME },
		{ Rect2(0, -150, 100, 500), Rect2(100, 100, 100, 300), BoundsCompare::SAME },
	};
	check_transformed_overlaps(Transform2D(0.0f, Point2(100, 100)), cases);
}

TEST_CASE("[Rect2] Overlap with a scaled rectangle") {
	const TransformedCase cases[] = {
		{ Rect2(50, 75, 100, 100), Rect2(100, 150, 200, 200), BoundsCompare::NONE },
		{ Rect2(175, 150, 100, 100), Rect2(350, 300, 50, 100), BoundsCompare::NONE },
		{ Rect2(250, 220, 100, 100), Rect2(), BoundsCompare::NONE },
		{ Rect2(-100, -50, 500, 400), Rect2(0, 100, 400, 300), BoundsCompare::SAME },
	};
	check_transformed_overlaps(Transform2D(0.0f, Size2(2.0f, 2.0f), 0.0f, Point2(0, 0)), cases);
}

TEST_CASE("[Rect2] Overlap with a rotated rectangle") {
	constexpr real_t root2 = Math::SQRT2;
	const Rect2 clipped_left(100 + 90 * root2, 100, 300 - 90 * root2, 300 - 90 * root2);
	const TransformedCase cases[] = {
		{ Rect2(100, 50, 20, 20), Rect2(15 * root2, 75 * root2, 20 * root2, 20 * root2), BoundsCompare::SAME },
		{ Rect2(80, 90, 20, 20), Rect2(0, 90 * root2, 5 * root2, 10 * root2), BoundsCompare::DIFFERS },
		{ Rect2(575, -50, 100, 100), Rect2(), BoundsCompare::DIFFERS },
		{ Rect2(0, -250, 600, 600), Rect2(0, 100, 400, 300), BoundsCompare::SAME },
		{ Rect2(0, -250, 1000, 1000), Rect2(0, 100, 400, 300), BoundsCompare::SAME },
		// These strips cross the rectangle without enclosing any of its corners.
		{ Rect2(75, 25, 500, 10), Rect2(100 - 35 * root2, 100, 300 + 10 * root2, 300), BoundsCompare::NONE },
		{ Rect2(-50, -100, 600, 10), clipped_left, BoundsCompare::NONE },
		{ Rect2(-50, -100, 1000, 10), clipped_left, BoundsCompare::NONE },
		{ Rect2(-95, -100, 600, 10), clipped_left, BoundsCompare::NONE },
		{ Rect2(-95, -100, 1000, 10), clipped_left, BoundsCompare::NONE },
		{ Rect2(-200, -100, 1000, 10), clipped_left, BoundsCompare::NONE },
	};
	check_transformed_overlaps(Transform2D(Math::PI / 4, Point2()), cases);
}

TEST_CASE("[Rect2] Overlap with a skewed rectangle") {
	constexpr real_t root2 = Math::SQRT2;
	const TransformedCase cases[] = {
		{ Rect2(300, 200, 100, 50), Rect2(300 - 125 * root2, 100 * root2, 100 + 25 * root2, 25 * root2), BoundsCompare::SAME },
		{ Rect2(550, 200, 100, 50), Rect2(550 - 125 * root2, 150, -150 + 125 * root2, -150 + 125 * root2), BoundsCompare::DIFFERS },
		{ Rect2(810, 550, 100, 50), Rect2(), BoundsCompare::DIFFERS },
		{ Rect2(0, 0, 2000, 1000), Rect2(0, 100, 400, 300), BoundsCompare::SAME },
		{ Rect2(-3000, 0, 4000, 3000), Rect2(0, 100, 400, 300), BoundsCompare::SAME },
		{ Rect2(-150, 130, 600, 450), Rect2(0, 100, 350, 300), BoundsCompare::NONE },
		{ Rect2(450, 130, 600, 450), Rect2(50, 100, 350, 300), BoundsCompare::NONE },
	};
	check_transformed_overlaps(Transform2D(0, Size2(1, 1), Math::PI / 4, Vector2(0, 0)), cases);
}

TEST_CASE("[Rect2] Enclosing another rectangle") {
	CHECK(kScreen.encloses(Rect2(0, 300, 100, 100)));
	CHECK_FALSE_MESSAGE(kScreen.encloses(Rect2(1200, 700, 100, 100)), "A rectangle sticking out is not enclosed.");
	CHECK_FALSE_MESSAGE(kScreen.encloses(Rect2(-4000, -4000, 100, 100)), "A rectangle far away is not enclosed.");
}

TEST_CASE("[Rect2] Expanding to reach a point") {
	expect_rect_near(kScreen.expand(Vector2(500, 600)), kScreen, "an inner point");
	expect_rect_near(kScreen.expand(Vector2(0, 0)), Rect2(0, 0, 1280, 820), "a point above");
}

TEST_CASE("[Rect2] The support point is the corner that reaches furthest along a direction") {
	struct Row {
		Vector2 direction;
		Vector2 support;
	};

	constexpr Rect2 rect(Vector2(-1.5, 2), Vector2(4, 5));
	const Row rows[] = {
		{ Vector2(1, 0), Vector2(2.5, 2) },
		{ Vector2(0.5, 1), Vector2(2.5, 7) },
		{ Vector2(0, -1), Vector2(-1.5, 2) },
		{ Vector2(0, -0.1), Vector2(-1.5, 2) },
		{ Vector2(), Vector2(-1.5, 2) },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(rect.get_support(row.direction) == row.support, vformat("Support along %s.", String(row.direction)));
	}
}

TEST_CASE("[Rect2] Growing and shrinking") {
	expect_rect_near(kScreen.grow(100), Rect2(-100, 0, 1480, 920), "grow by 100");
	expect_rect_near(kScreen.grow(-100), Rect2(100, 200, 1080, 520), "shrink by 100");
	// Shrinking past the middle turns the size negative.
	expect_rect_near(kScreen.grow(-4000), Rect2(4000, 4100, -6720, -7280), "shrink by 4000");

	expect_rect_near(kScreen.grow_individual(100, 200, 300, 400), Rect2(-100, -100, 1680, 1320), "grow each side by its own amount");
	expect_rect_near(kScreen.grow_individual(-100, 200, 300, -400), Rect2(100, -100, 1480, 520), "grow some sides and shrink others");

	expect_rect_near(kScreen.grow_side(SIDE_TOP, 500), Rect2(0, -400, 1280, 1220), "grow the top");
	expect_rect_near(kScreen.grow_side(SIDE_TOP, -500), Rect2(0, 600, 1280, 220), "shrink the top");
}

struct PointRow {
	Vector2 point;
	bool inside;
	const char *label;
};

template <size_t N>
void check_points(const Rect2 &in_rect, const PointRow (&in_rows)[N]) {
	for (const PointRow &row : in_rows) {
		CHECK_MESSAGE(in_rect.has_point(row.point) == row.inside, vformat("Point %s.", row.label));
	}
}

TEST_CASE("[Rect2] Points inside and on the edges") {
	const Rect2 rect = kScreen;
	const Vector2 end = rect.position + rect.size;

	// The top and left edges belong to the rectangle. The bottom and right edges do not.
	const PointRow rows[] = {
		{ Vector2(500, 600), true, "inside" },
		{ Vector2(0, 0), false, "outside" },
		{ rect.position, true, "at the position" },
		{ rect.position + Vector2(1, 1), true, "just inside the position" },
		{ rect.position + Vector2(1, -1), false, "just above the top edge" },
		{ end, false, "at the end" },
		{ end + Vector2(1, 1), false, "just past the end" },
		{ end + Vector2(-1, -1), true, "just inside the end" },
		{ end + Vector2(-1, 1), false, "just below the bottom edge" },
		{ rect.position + Vector2(0, 10), true, "on the left edge" },
		{ rect.position + Vector2(rect.size.x, 10), false, "on the right edge" },
		{ rect.position + Vector2(10, 0), true, "on the top edge" },
		{ rect.position + Vector2(10, rect.size.y), false, "on the bottom edge" },
	};
	check_points(rect, rows);
}

TEST_CASE("[Rect2] Edges of a rectangle at a negative position") {
	const Rect2 rect(-4000, -200, 1280, 720);
	const PointRow rows[] = {
		{ rect.position + Vector2(0, 10), true, "on the left edge" },
		{ rect.position + Vector2(rect.size.x, 10), false, "on the right edge" },
		{ rect.position + Vector2(10, 0), true, "on the top edge" },
		{ rect.position + Vector2(10, rect.size.y), false, "on the bottom edge" },
	};
	check_points(rect, rows);
}

TEST_CASE("[Rect2] Merging with another rectangle") {
	expect_rect_near(kScreen.merge(Rect2(0, 300, 100, 100)), kScreen, "a rectangle inside");
	expect_rect_near(kScreen.merge(Rect2(1200, 700, 100, 100)), Rect2(0, 100, 1300, 720), "a rectangle sticking out on the right");
	expect_rect_near(kScreen.merge(Rect2(-4000, -4000, 100, 100)), Rect2(-4000, -4000, 5280, 4820), "a rectangle far away");
}

TEST_CASE("[Rect2] A rectangle is finite only when position and size are") {
	constexpr Vector2 healthy(0, 1);
	constexpr Vector2 broken(Math::NaN, Math::NaN);

	CHECK(Rect2(healthy, healthy).is_finite());
	CHECK_FALSE(Rect2(broken, healthy).is_finite());
	CHECK_FALSE(Rect2(healthy, broken).is_finite());
	CHECK_FALSE(Rect2(broken, broken).is_finite());
}

} // namespace TestRect2

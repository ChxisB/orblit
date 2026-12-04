/**************************************************************************/
/*  test_rect2i.cpp                                                       */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_rect2i)

#include "core/math/rect2.h"
#include "core/math/rect2i.h"

namespace TestRect2i {

void expect_rect(const Rect2i &in_actual, const Rect2i &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual == in_expected, vformat("%s: got %s, expected %s.", in_label, String(in_actual), String(in_expected)));
}

// Most cases use this rectangle. It is a 1280 by 720 screen that sits 100 units below the origin.
constexpr Rect2i kScreen(0, 100, 1280, 720);

TEST_CASE("[Rect2i] The same rectangle built in different ways is equal") {
	constexpr Rect2i from_vectors(Vector2i(0, 100), Vector2i(1280, 720));
	constexpr Rect2i copy(kScreen);
	const Rect2i from_floats(Rect2(0, 100, 1280, 720));

	static_assert(kScreen == from_vectors, "Building from two vectors must match building from four numbers.");
	static_assert(kScreen == copy, "A copy must match the original.");
	CHECK(kScreen == from_floats);
}

TEST_CASE("[Rect2i] Text form lists position and size") {
	// This also depends on the text form of Vector2i.
	CHECK(String(kScreen) == "[P: (0, 100), S: (1280, 720)]");
}

TEST_CASE("[Rect2i] Getters") {
	CHECK(kScreen.get_position() == Vector2i(0, 100));
	CHECK(kScreen.get_size() == Vector2i(1280, 720));
	CHECK(kScreen.get_end() == Vector2i(1280, 820));
	CHECK(kScreen.get_center() == Vector2i(640, 460));
	// The center of an odd size rounds down to a whole number.
	CHECK(Rect2i(0, 100, 1281, 721).get_center() == Vector2i(640, 460));
}

TEST_CASE("[Rect2i] Setters") {
	Rect2i rect = kScreen;
	rect.set_end(Vector2i(4000, 4000));
	expect_rect(rect, Rect2i(0, 100, 4000, 3900), "set_end keeps the position and changes the size");

	rect = kScreen;
	rect.set_position(Vector2i(4000, 4000));
	expect_rect(rect, Rect2i(4000, 4000, 1280, 720), "set_position keeps the size");

	rect = kScreen;
	rect.set_size(Vector2i(4000, 4000));
	expect_rect(rect, Rect2i(0, 100, 4000, 4000), "set_size keeps the position");
}

TEST_CASE("[Rect2i] The area follows the sign of the size") {
	struct Row {
		Rect2i rect;
		int area;
	};

	// A negative width or height flips the sign. Both negative flips it back.
	const Row rows[] = {
		{ Rect2i(0, 100, 1280, 720), 921'600 },
		{ Rect2i(0, 100, -1280, -720), 921'600 },
		{ Rect2i(0, 100, 1280, -720), -921'600 },
		{ Rect2i(0, 100, -1280, 720), -921'600 },
		{ Rect2i(0, 100, 0, 720), 0 },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(row.rect.get_area() == row.area, vformat("Area of %s.", String(row.rect)));
	}

	CHECK(kScreen.has_area());
	CHECK_FALSE_MESSAGE(Rect2i(0, 100, 0, 500).has_area(), "No width means no area.");
	CHECK_FALSE_MESSAGE(Rect2i(0, 100, 500, 0).has_area(), "No height means no area.");
	CHECK_FALSE_MESSAGE(Rect2i(0, 100, 0, 0).has_area(), "No size means no area.");
}

TEST_CASE("[Rect2i] Absolute form has a positive size") {
	expect_rect(Rect2i(0, 100, 1280, 720).abs(), Rect2i(0, 100, 1280, 720), "already positive");
	expect_rect(Rect2i(0, -100, 1280, 720).abs(), Rect2i(0, -100, 1280, 720), "negative position only");
	expect_rect(Rect2i(0, -100, -1280, -720).abs(), Rect2i(-1280, -820, 1280, 720), "both sizes negative");
	expect_rect(Rect2i(0, 100, -1280, 720).abs(), Rect2i(-1280, 100, 1280, 720), "only the width negative");
}

TEST_CASE("[Rect2i] Overlap with another rectangle") {
	struct Row {
		Rect2i other;
		bool overlaps;
		Rect2i overlap;
		const char *label;
	};

	const Row rows[] = {
		{ Rect2i(0, 300, 100, 100), true, Rect2i(0, 300, 100, 100), "fully inside" },
		// The screen sits 100 units down, so the overlap is only 100 high.
		{ Rect2i(1200, 700, 100, 100), true, Rect2i(1200, 700, 80, 100), "sticking out on the right" },
		{ Rect2i(-4000, -4000, 100, 100), false, Rect2i(), "far away" },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(kScreen.intersects(row.other) == row.overlaps, vformat("intersects, other rectangle %s.", row.label));
		expect_rect(kScreen.intersection(row.other), row.overlap, row.label);
	}

	CHECK_FALSE_MESSAGE(Rect2i(0, 0, 2, 2).intersects(Rect2i(2, 2, 2, 2)), "Rectangles that only share a corner do not overlap.");
}

TEST_CASE("[Rect2i] Enclosing another rectangle") {
	CHECK(kScreen.encloses(Rect2i(0, 300, 100, 100)));
	CHECK_FALSE_MESSAGE(kScreen.encloses(Rect2i(1200, 700, 100, 100)), "A rectangle sticking out is not enclosed.");
	CHECK_FALSE_MESSAGE(kScreen.encloses(Rect2i(-4000, -4000, 100, 100)), "A rectangle far away is not enclosed.");
	CHECK_MESSAGE(kScreen.encloses(kScreen), "A rectangle encloses itself.");
}

TEST_CASE("[Rect2i] Expanding to reach a point") {
	expect_rect(kScreen.expand(Vector2i(500, 600)), kScreen, "an inner point");
	expect_rect(kScreen.expand(Vector2i(0, 0)), Rect2i(0, 0, 1280, 820), "a point above");
}

TEST_CASE("[Rect2i] Growing and shrinking") {
	expect_rect(kScreen.grow(100), Rect2i(-100, 0, 1480, 920), "grow by 100");
	expect_rect(kScreen.grow(-100), Rect2i(100, 200, 1080, 520), "shrink by 100");
	// Shrinking past the middle turns the size negative.
	expect_rect(kScreen.grow(-4000), Rect2i(4000, 4100, -6720, -7280), "shrink by 4000");

	expect_rect(kScreen.grow_individual(100, 200, 300, 400), Rect2i(-100, -100, 1680, 1320), "grow each side by its own amount");
	expect_rect(kScreen.grow_individual(-100, 200, 300, -400), Rect2i(100, -100, 1480, 520), "grow some sides and shrink others");

	expect_rect(kScreen.grow_side(SIDE_TOP, 500), Rect2i(0, -400, 1280, 1220), "grow the top");
	expect_rect(kScreen.grow_side(SIDE_TOP, -500), Rect2i(0, 600, 1280, 220), "shrink the top");
}

struct PointRow {
	Vector2i point;
	bool inside;
	const char *label;
};

template <size_t N>
void check_points(const Rect2i &in_rect, const PointRow (&in_rows)[N]) {
	for (const PointRow &row : in_rows) {
		CHECK_MESSAGE(in_rect.has_point(row.point) == row.inside, vformat("Point %s.", row.label));
	}
}

TEST_CASE("[Rect2i] Points inside and on the edges") {
	const Rect2i rect = kScreen;
	const Vector2i end = rect.position + rect.size;

	// The top and left edges belong to the rectangle. The bottom and right edges do not.
	const PointRow rows[] = {
		{ Vector2i(500, 600), true, "inside" },
		{ Vector2i(0, 0), false, "outside" },
		{ rect.position, true, "at the position" },
		{ rect.position + Vector2i(1, 1), true, "just inside the position" },
		{ rect.position + Vector2i(1, -1), false, "just above the top edge" },
		{ end, false, "at the end" },
		{ end + Vector2i(1, 1), false, "just past the end" },
		{ end + Vector2i(-1, -1), true, "just inside the end" },
		{ end + Vector2i(-1, 1), false, "just below the bottom edge" },
		{ rect.position + Vector2i(0, 10), true, "on the left edge" },
		{ rect.position + Vector2i(rect.size.x, 10), false, "on the right edge" },
		{ rect.position + Vector2i(10, 0), true, "on the top edge" },
		{ rect.position + Vector2i(10, rect.size.y), false, "on the bottom edge" },
	};
	check_points(rect, rows);
}

TEST_CASE("[Rect2i] Edges of a rectangle at a negative position") {
	const Rect2i rect(-4000, -200, 1280, 720);
	const PointRow rows[] = {
		{ rect.position + Vector2i(0, 10), true, "on the left edge" },
		{ rect.position + Vector2i(rect.size.x, 10), false, "on the right edge" },
		{ rect.position + Vector2i(10, 0), true, "on the top edge" },
		{ rect.position + Vector2i(10, rect.size.y), false, "on the bottom edge" },
	};
	check_points(rect, rows);
}

TEST_CASE("[Rect2i] Merging with another rectangle") {
	expect_rect(kScreen.merge(Rect2i(0, 300, 100, 100)), kScreen, "a rectangle inside");
	expect_rect(kScreen.merge(Rect2i(1200, 700, 100, 100)), Rect2i(0, 100, 1300, 720), "a rectangle sticking out on the right");
	expect_rect(kScreen.merge(Rect2i(-4000, -4000, 100, 100)), Rect2i(-4000, -4000, 5280, 4820), "a rectangle far away");
}

} // namespace TestRect2i

/**************************************************************************/
/*  test_texture_region_geometry.cpp                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_texture_region_geometry)

#ifdef TOOLS_ENABLED

#include "editor/scene/texture/texture_region_geometry.h"

namespace TestTextureRegionGeometry {

using namespace TextureRegionGeometry;

static Point2 keep_point(const Point2 &p_point) {
	return p_point;
}

TEST_CASE("[Editor] Region handles sit just outside the region") {
	const Rect2 region(10, 10, 20, 10);
	CHECK(find_handle(region, Point2(8, 8), 2, 3) == 0);
	CHECK(find_handle(region, Point2(32, 15), 2, 3) == 3);
	CHECK(find_handle(region, Point2(32, 22), 2, 3) == 4);
	CHECK(find_handle(region, Point2(20, 15), 2, 3) == -1);
}

TEST_CASE("[Editor] Margin lines are measured in from their own side") {
	const Rect2 region(10, 10, 20, 10);
	const float widths[MARGIN_COUNT] = { 2, 3, 4, 5 };
	CHECK(find_margin(region, widths, Point2(100, 12), 1) == 0);
	CHECK(find_margin(region, widths, Point2(100, 17), 1) == 1);
	CHECK(find_margin(region, widths, Point2(14, 100), 1) == 2);
	CHECK(find_margin(region, widths, Point2(25, 100), 1) == 3);
	CHECK(find_margin(region, widths, Point2(100, 100), 1) == -1);
	CHECK(margin_width_at(region, 1, Point2(0, 15)) == doctest::Approx(5));
}

TEST_CASE("[Editor] A grid snaps each axis to its nearest line") {
	const SnapGrid grid = { Vector2(), Vector2(8, 8), Vector2() };
	CHECK(grid.snap(Point2(11, 13)) == Point2(8, 16));
}

TEST_CASE("[Editor] Dragging a region handle keeps the opposite side still") {
	HandleDrag drag;
	drag.start = Rect2(10, 10, 20, 10);

	drag.handle = 0;
	CHECK(resize_by_handle(drag, Point2(0, 0), keep_point) == Rect2(0, 0, 30, 20));
	drag.handle = 4;
	CHECK(resize_by_handle(drag, Point2(50, 40), keep_point) == Rect2(10, 10, 40, 30));
	// An edge handle ignores the other axis.
	drag.handle = 3;
	CHECK(resize_by_handle(drag, Point2(50, 90), keep_point) == Rect2(10, 10, 40, 10));

	drag.handle = 4;
	drag.keep_ratio = true;
	CHECK(resize_by_handle(drag, Point2(50, 22), keep_point) == Rect2(10, 10, 40, 20));

	drag.keep_ratio = false;
	drag.from_center = true;
	CHECK(resize_by_handle(drag, Point2(40, 25), keep_point) == Rect2(0, 5, 40, 20));
}

TEST_CASE("[Editor] Slicing boxes each separate blob of opaque pixels") {
	// Two posts joined along the bottom, and a dot well away from them.
	const char *image[5] = {
		"#...#....",
		"#...#....",
		"#...#....",
		"#...#...#",
		"#####....",
	};
	List<Rect2> islands;
	find_islands(
			Size2i(9, 5), [&image](int p_x, int p_y) { return image[p_y][p_x] == '#'; }, islands);

	REQUIRE(islands.size() == 2);
	CHECK(islands.front()->get() == Rect2(0, 0, 5, 5));
	CHECK(islands.back()->get() == Rect2(8, 3, 1, 1));
}

} // namespace TestTextureRegionGeometry

#endif // TOOLS_ENABLED

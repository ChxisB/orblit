/**************************************************************************/
/*  test_composition_guides.cpp                                           */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_composition_guides)

#ifdef TOOLS_ENABLED

#include "editor/scene/spatial/composition_guides.h"

namespace TestCompositionGuides {

using namespace CompositionGuides;

TEST_CASE("[Editor] A frame is the largest rectangle of its ratio, centered") {
	SUBCASE("a wide size leaves bars at the sides") {
		const Rect2 frame = get_frame(Size2(1000, 500), 1.0);
		CHECK(frame.size.is_equal_approx(Size2(500, 500)));
		CHECK(frame.position.is_equal_approx(Point2(250, 0)));
	}

	SUBCASE("a tall size leaves bars above and below") {
		const Rect2 frame = get_frame(Size2(400, 800), 2.0);
		CHECK(frame.size.is_equal_approx(Size2(400, 200)));
		CHECK(frame.position.is_equal_approx(Point2(0, 300)));
	}

	SUBCASE("a matching size is the whole size") {
		CHECK(get_frame(Size2(1600, 900), 16.0 / 9.0).is_equal_approx(Rect2(0, 0, 1600, 900)));
	}

	SUBCASE("no ratio, or no size, is the whole size") {
		CHECK(get_frame(Size2(300, 200), 0).is_equal_approx(Rect2(0, 0, 300, 200)));
		CHECK(get_frame(Size2(0, 0), 2.0).is_equal_approx(Rect2(0, 0, 0, 0)));
	}
}

TEST_CASE("[Editor] The mask covers what lies outside the frame") {
	const Size2 size(1000, 500);

	SUBCASE("bars at the sides give two strips") {
		const Vector<Rect2> mask = get_mask(size, get_frame(size, 1.0));
		REQUIRE(mask.size() == 2);
		CHECK(mask[0].is_equal_approx(Rect2(0, 0, 250, 500)));
		CHECK(mask[1].is_equal_approx(Rect2(750, 0, 250, 500)));
	}

	SUBCASE("bars above and below give two strips") {
		const Vector<Rect2> mask = get_mask(size, get_frame(size, 4.0));
		REQUIRE(mask.size() == 2);
		CHECK(mask[0].is_equal_approx(Rect2(0, 0, 1000, 125)));
		CHECK(mask[1].is_equal_approx(Rect2(0, 375, 1000, 125)));
	}

	SUBCASE("a frame that fills the size gives none") {
		CHECK(get_mask(size, Rect2(Point2(), size)).is_empty());
	}
}

TEST_CASE("[Editor] Each guide adds its own lines") {
	const Rect2 frame(10, 20, 300, 150);

	SUBCASE("no guide gives no line") {
		CHECK(get_lines(frame, 0).is_empty());
	}

	SUBCASE("thirds are two vertical and two horizontal lines") {
		const Vector<Point2> lines = get_lines(frame, 1 << GUIDE_THIRDS);
		REQUIRE(lines.size() == 8);
		CHECK(lines[0].is_equal_approx(Point2(110, 20)));
		CHECK(lines[1].is_equal_approx(Point2(110, 170)));
		CHECK(lines[2].is_equal_approx(Point2(10, 70)));
		CHECK(lines[3].is_equal_approx(Point2(310, 70)));
		CHECK(lines[4].is_equal_approx(Point2(210, 20)));
		CHECK(lines[7].is_equal_approx(Point2(310, 120)));
	}

	SUBCASE("center is one vertical and one horizontal line") {
		const Vector<Point2> lines = get_lines(frame, 1 << GUIDE_CENTER);
		REQUIRE(lines.size() == 4);
		CHECK(lines[0].is_equal_approx(Point2(160, 20)));
		CHECK(lines[3].is_equal_approx(Point2(310, 95)));
	}

	SUBCASE("diagonals join the corners") {
		const Vector<Point2> lines = get_lines(frame, 1 << GUIDE_DIAGONALS);
		REQUIRE(lines.size() == 4);
		CHECK(lines[0].is_equal_approx(Point2(10, 20)));
		CHECK(lines[1].is_equal_approx(Point2(310, 170)));
		CHECK(lines[2].is_equal_approx(Point2(310, 20)));
		CHECK(lines[3].is_equal_approx(Point2(10, 170)));
	}

	SUBCASE("the square is as wide as the short side and centered") {
		const Vector<Point2> lines = get_lines(frame, 1 << GUIDE_SQUARE);
		REQUIRE(lines.size() == 8);
		CHECK(lines[0].is_equal_approx(Point2(85, 20)));
		CHECK(lines[1].is_equal_approx(Point2(235, 20)));
		CHECK(lines[4].is_equal_approx(Point2(235, 170)));
		CHECK(lines[7].is_equal_approx(Point2(85, 20)));
	}

	SUBCASE("guides add up") {
		CHECK(get_lines(frame, (1 << GUIDE_THIRDS) | (1 << GUIDE_CENTER)).size() == 12);
	}
}

TEST_CASE("[Editor] The frame ratios are valid") {
	for (const FrameRatio &ratio : FRAME_RATIOS) {
		CHECK(ratio.ratio > 1.0);
	}
}

} // namespace TestCompositionGuides

#endif // TOOLS_ENABLED

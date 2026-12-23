/**************************************************************************/
/*  test_animation_track_overlays.cpp                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_track_overlays)

#ifdef TOOLS_ENABLED

#include "editor/animation/animation_track_overlays.h"

namespace TestAnimationTrackOverlays {

using namespace AnimationTrackOverlays;

TimeView make_view() {
	TimeView view;
	view.length = 10;
	view.scroll = 0;
	view.scale = 100;
	view.limit = 200;
	view.limit_end = 900;
	return view;
}

TEST_CASE("[Editor] The unavailable area starts where the animation ends") {
	TimeView view = make_view();
	CHECK(get_unavailable_start(view) == 1200);

	view.scroll = 2;
	CHECK(get_unavailable_start(view) == 1000);
}

TEST_CASE("[Editor] The unavailable area never starts left of the time area") {
	TimeView view = make_view();
	view.scroll = 20;
	CHECK(get_unavailable_start(view) == 200);
}

TEST_CASE("[Editor] A section outside the animation is not shown") {
	const TimeView view = make_view();
	CHECK_FALSE(get_section_span(10, 12, view).visible);
	CHECK_FALSE(get_section_span(-3, -1, view).visible);
	CHECK(get_section_span(0, 3, view).visible);
}

TEST_CASE("[Editor] A section is clipped to the time area") {
	TimeView view = make_view();
	view.scroll = 1;

	const PixelSpan span = get_section_span(0, 9, view);
	REQUIRE(span.visible);
	// The start lies left of the visible window, the end lies right of it.
	CHECK(span.begin == doctest::Approx(200));
	CHECK(span.end == doctest::Approx(900));

	const PixelSpan inner = get_section_span(2, 4, view);
	CHECK(inner.begin == doctest::Approx(300));
	CHECK(inner.end == doctest::Approx(500));
}

TEST_CASE("[Editor] A section may start before time zero and end past the length") {
	const TimeView view = make_view();
	const PixelSpan span = get_section_span(-2, 30, view);
	REQUIRE(span.visible);
	CHECK(span.begin == doctest::Approx(200));
	CHECK(span.end == doctest::Approx(900));
}

TEST_CASE("[Editor] A marker column exists only inside the time area") {
	const TimeView view = make_view();
	float x = 0;

	CHECK(find_marker_column(1, view, x));
	CHECK(x == doctest::Approx(300));

	CHECK_FALSE(find_marker_column(-0.5, view, x));
	// The right edge belongs to the button column.
	CHECK_FALSE(find_marker_column(7, view, x));
	CHECK(x == doctest::Approx(900));
}

} //namespace TestAnimationTrackOverlays

#endif

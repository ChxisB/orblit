/**************************************************************************/
/*  test_entity_overlay_math.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_entity_overlay_math)

#ifdef TOOLS_ENABLED

#include "core/math/math_funcs.h"
#include "editor/scene/spatial/entity_spatial_overlay_math.h"

namespace TestEntityOverlayMath {

using namespace EntityOverlayMath;

TEST_CASE("[Editor] A turn under one circle is shown as it is") {
	const DisplayAngle display = get_display_angle(-1.5f);
	CHECK(display.angle == doctest::Approx(-1.5));
	CHECK(display.abs_angle == doctest::Approx(1.5));
}

TEST_CASE("[Editor] A turn beyond one circle shows the part past the last circle") {
	const DisplayAngle forward = get_display_angle(7.0f);
	CHECK(forward.angle == doctest::Approx(7.0 - Math::TAU).epsilon(1e-4));
	const DisplayAngle backward = get_display_angle(-7.0f);
	CHECK(backward.angle == doctest::Approx(-(7.0 - Math::TAU)).epsilon(1e-4));
	CHECK(backward.abs_angle == doctest::Approx(7.0 - Math::TAU).epsilon(1e-4));
}

TEST_CASE("[Editor] A turn of whole circles shows a full circle") {
	const DisplayAngle display = get_display_angle(float(Math::TAU * 2.0));
	CHECK(display.abs_angle == doctest::Approx(Math::TAU).epsilon(1e-4));
	CHECK(display.angle > 0.0f);
}

TEST_CASE("[Editor] The arc fan has at least eight segments and at most sixty four") {
	CHECK(get_fan_segment_count(0.001f) == 8);
	CHECK(get_fan_segment_count(0.2f) == 64);
	CHECK(get_fan_segment_count(float(Math::TAU)) == 64);
}

TEST_CASE("[Editor] The frame of the arc is orthonormal and in the plane of the axis") {
	const Vector3 axis(0, 1, 0);
	const ArcFrame frame = get_arc_frame(axis, Vector3(2, 3, 0));
	CHECK(frame.right.is_equal_approx(Vector3(1, 0, 0)));
	CHECK(frame.forward.is_equal_approx(Vector3(0, 0, -1)));
	CHECK(frame.right.dot(axis) == doctest::Approx(0.0));
}

TEST_CASE("[Editor] Ring points lie on the circle around the center") {
	const ArcFrame frame = get_arc_frame(Vector3(0, 1, 0), Vector3(1, 0, 0));
	const Vector3 center(1, 1, 1);
	CHECK(get_ring_point(center, 2.0, frame, 0.0f).is_equal_approx(Vector3(3, 1, 1)));
	CHECK(get_ring_point(center, 2.0, frame, float(Math::PI / 2)).is_equal_approx(Vector3(1, 1, -1)));
}

TEST_CASE("[Editor] The log bar runs from top to bottom over the range") {
	CHECK(get_log_bar_position(1.0, 1.0, 99.0) == doctest::Approx(1.0));
	CHECK(get_log_bar_position(100.0, 1.0, 99.0) == doctest::Approx(0.0));
	const real_t middle = get_log_bar_position(10.0, 1.0, 99.0);
	CHECK(middle > 0.0);
	CHECK(middle < 1.0);
}

TEST_CASE("[Editor] The preview frame keeps the aspect inside the viewport") {
	const Rect2 wide = get_preview_frame(Size2(200, 200), 2.0, true);
	CHECK(wide.is_equal_approx(Rect2(0, 50, 200, 100)));
	const Rect2 tall = get_preview_frame(Size2(200, 100), 0.5, false);
	CHECK(tall.is_equal_approx(Rect2(75, 0, 50, 100)));
	// A frame wider than the viewport is cut at its edges.
	const Rect2 cut = get_preview_frame(Size2(100, 100), 2.0, false);
	CHECK(cut.is_equal_approx(Rect2(0, 0, 100, 100)));
}

} //namespace TestEntityOverlayMath

#endif // TOOLS_ENABLED

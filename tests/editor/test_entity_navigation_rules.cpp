/**************************************************************************/
/*  test_entity_navigation_rules.cpp                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_entity_navigation_rules)

#ifdef TOOLS_ENABLED

#include "editor/scene/spatial/entity_spatial_navigation_rules.h"

namespace TestEntityNavigationRules {

using namespace EntityNavigationRules;

TEST_CASE("[Editor] A pad pushes harder the further the stick is, up to a cap") {
	CHECK(get_stick_speed_factor(View3DController::NAV_MODE_PAN, 0, 100) == doctest::Approx(0.0));
	CHECK(get_stick_speed_factor(View3DController::NAV_MODE_PAN, 50, 100) == doctest::Approx(0.5));
	CHECK(get_stick_speed_factor(View3DController::NAV_MODE_PAN, 1000, 100) == doctest::Approx(3.0));
}

TEST_CASE("[Editor] Moving needs more stick travel than looking, and looking more than panning") {
	const real_t move = get_stick_speed_factor(View3DController::NAV_MODE_MOVE, 100, 100);
	const real_t look = get_stick_speed_factor(View3DController::NAV_MODE_LOOK, 100, 100);
	const real_t pan = get_stick_speed_factor(View3DController::NAV_MODE_PAN, 100, 100);
	CHECK(move == doctest::Approx(0.01));
	CHECK(look == doctest::Approx(0.4));
	CHECK(pan == doctest::Approx(1.0));
	CHECK(get_stick_speed_factor(View3DController::NAV_MODE_ZOOM, 50, 100) == doctest::Approx(0.5));
	CHECK(get_stick_speed_factor(View3DController::NAV_MODE_ORBIT, 50, 100) == doctest::Approx(0.5));
}

TEST_CASE("[Editor] A camera that looks along -Z shows +X right and +Y up, and sorts the far ends first") {
	const Vector<AxisPoint> points = get_axis_points(Basis(), Vector2(50, 50), 20);
	REQUIRE(points.size() == 5);

	// Z points at the camera, so it collapses to one point at the center.
	const AxisPoint &front = points[points.size() - 1];
	CHECK(front.screen_point == Vector2(50, 50));
	CHECK(front.z_axis == doctest::Approx(1.0));

	for (int i = 1; i < points.size(); i++) {
		CHECK(points[i - 1].z_axis <= points[i].z_axis);
	}
	for (const AxisPoint &point : points) {
		if (point.axis == 0) {
			CHECK(point.screen_point.x == doctest::Approx(70));
		}
		if (point.axis == 1) {
			CHECK(point.screen_point.y == doctest::Approx(30));
		}
	}
}

TEST_CASE("[Editor] A tilted view has two ends per axis") {
	Basis tilted;
	tilted.rotate(Vector3(1, 0, 0), 0.5);
	const Vector<AxisPoint> points = get_axis_points(tilted, Vector2(0, 0), 10);
	CHECK(points.size() == 6);

	int positives = 0;
	for (const AxisPoint &point : points) {
		if (point.is_positive) {
			positives++;
			CHECK(point.axis < 3);
		} else {
			CHECK(point.axis >= 3);
		}
	}
	CHECK(positives == 3);
}

TEST_CASE("[Editor] A focused axis end is bright, and a far one is faint") {
	// The fade is not clamped, so an end in front of the center is more than opaque and draws as opaque.
	const Color base(0.8, 0.2, 0.2);

	const AxisPalette focused = get_axis_palette(base, true, false, -1.0);
	CHECK(focused.fill.a == doctest::Approx(1.0));
	CHECK(focused.label == Color(1, 1, 1, 1));

	const AxisPalette near_end = get_axis_palette(base, false, true, 0.0);
	const AxisPalette far_end = get_axis_palette(base, false, true, -1.0);
	CHECK(near_end.fill.a == doctest::Approx(1.0));
	CHECK(get_axis_palette(base, false, true, 1.0).fill.a > 1.0);
	CHECK(far_end.fill.a == doctest::Approx(0.35));
	CHECK(far_end.fill.a < near_end.fill.a);
}

TEST_CASE("[Editor] A negative end hides its label until it is focused") {
	const Color base(0.2, 0.8, 0.2);
	CHECK(get_axis_palette(base, false, false, 1.0).label.a == doctest::Approx(0.0));
	CHECK(get_axis_palette(base, false, true, 1.0).label.a > 0.0);
}

TEST_CASE("[Editor] Axis labels follow the axis number and the sign") {
	CHECK(get_axis_label(0, true) == "X");
	CHECK(get_axis_label(1, true) == "Y");
	CHECK(get_axis_label(2, true) == "Z");
	CHECK(get_axis_label(3, false) == "-X");
	CHECK(get_axis_label(5, false) == "-Z");
}

} //namespace TestEntityNavigationRules

#endif // TOOLS_ENABLED

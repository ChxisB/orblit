/**************************************************************************/
/*  test_path_planar_rules.cpp                                            */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_path_planar_rules)

#ifdef TOOLS_ENABLED

#include "editor/scene/planar/path_planar_handles.h"
#include "editor/scene/planar/path_planar_rules.h"

namespace TestPathPlanarRules {

// Three points in a line, with a handle pulled out of the middle one.
static Ref<Curve2D> bent_line() {
	Ref<Curve2D> curve;
	curve.instantiate();
	curve->add_point(Vector2(0, 0));
	curve->add_point(Vector2(100, 0), Vector2(), Vector2(0, 50));
	curve->add_point(Vector2(200, 0));
	return curve;
}

TEST_CASE("[Editor][PathPlanarRules] A mirrored handle points the other way") {
	CHECK(path_planar_rules::mirrored_handle(Vector2(30, 0), true, 5) == Vector2(-30, 0));
	CHECK(path_planar_rules::mirrored_handle(Vector2(30, 0), false, 5) == Vector2(-5, 0));
}

TEST_CASE("[Editor][PathPlanarRules] An offset belongs to the segment that spans it") {
	Ref<Curve2D> curve;
	curve.instantiate();
	for (int i = 0; i < 4; i++) {
		curve->add_point(Vector2(i * 100, 0));
	}
	CHECK(path_planar_rules::segment_at_offset(curve, 50) == 0);
	CHECK(path_planar_rules::segment_at_offset(curve, 150) == 1);
	CHECK(path_planar_rules::segment_at_offset(curve, 250) == 2);
	CHECK(path_planar_rules::segment_at_offset(curve, 1000) == 2);
}

TEST_CASE("[Editor][PathPlanarRules] Points and handles are both in reach") {
	const Ref<Curve2D> curve = bent_line();
	const Transform2D to_screen(0, Vector2(10, 10));
	CHECK(path_planar_rules::is_near_handle(curve, to_screen, Vector2(12, 10), 4));
	CHECK(path_planar_rules::is_near_handle(curve, to_screen, Vector2(110, 60), 4));
	CHECK_FALSE(path_planar_rules::is_near_handle(curve, to_screen, Vector2(60, 10), 4));
}

TEST_CASE("[Editor][PathPlanarRules] A drag takes the side it leans toward") {
	CHECK(path_planar_rules::leans_toward(Vector2(-1, 0.1), Vector2(-100, 0), Vector2(100, 0)));
	CHECK_FALSE(path_planar_rules::leans_toward(Vector2(1, 0.1), Vector2(-100, 0), Vector2(100, 0)));
}

TEST_CASE("[Editor][PathPlanarRules] Only pulled out handles are drawn") {
	Path2DHandles handles;
	handles.lay_out(bent_line(), Transform2D(), Size2(8, 8), Size2(6, 6));
	REQUIRE(handles.lines.size() == 2);
	CHECK(handles.lines[0] == Vector2(100, 0));
	CHECK(handles.lines[1] == Vector2(100, 50));
	REQUIRE(handles.controls.size() == 1);
	CHECK(handles.controls[0].get_origin() == Vector2(100, 50));
	CHECK(handles.sharp_points.size() == 2);
	REQUIRE(handles.smooth_points.size() == 1);
	CHECK(handles.smooth_points[0].get_scale() == Size2(4, 4));

	// Laying out again starts over.
	handles.lay_out(bent_line(), Transform2D(), Size2(8, 8), Size2(6, 6));
	CHECK(handles.controls.size() == 1);
}

} // namespace TestPathPlanarRules

#endif // TOOLS_ENABLED

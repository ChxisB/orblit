/**************************************************************************/
/*  test_entity_focus_rules.cpp                                           */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_entity_focus_rules)

#ifdef TOOLS_ENABLED

#include "core/math/math_funcs.h"
#include "editor/scene/spatial/entity_spatial_focus_rules.h"

namespace TestEntityFocusRules {

using namespace EntityFocusRules;

TEST_CASE("[Editor] No points give the origin") {
	const PointAverage average;
	CHECK(average.get_center() == Vector3());
}

TEST_CASE("[Editor] One point is its own center") {
	PointAverage average;
	average.add(Vector3(1, 2, 3));
	CHECK(average.get_center() == Vector3(1, 2, 3));
}

TEST_CASE("[Editor] Points that are not finite are left out of the center") {
	PointAverage average;
	average.add(Vector3(2, 0, 0));
	average.add(Vector3(Math::INF, 0, 0));
	average.add(Vector3(0, Math::NaN, 0));
	average.add(Vector3(4, 6, 0));
	CHECK(average.get_center().is_equal_approx(Vector3(3, 3, 0)));
}

TEST_CASE("[Editor] The bounds are not valid until something is added") {
	const FocusBounds bounds;
	CHECK_FALSE(bounds.is_valid());
}

TEST_CASE("[Editor] A first point makes a box of no size and later points grow it") {
	FocusBounds bounds;
	bounds.add_point(Vector3(1, 1, 1));
	CHECK(bounds.is_valid());
	CHECK(bounds.get_box().get_size() == Vector3());

	bounds.add_point(Vector3(3, -1, 1));
	CHECK(bounds.get_box().position.is_equal_approx(Vector3(1, -1, 1)));
	CHECK(bounds.get_box().get_size().is_equal_approx(Vector3(2, 2, 0)));
}

TEST_CASE("[Editor] A first box is taken as it is and later boxes are merged") {
	FocusBounds bounds;
	bounds.add_box(AABB(Vector3(0, 0, 0), Vector3(1, 1, 1)));
	CHECK(bounds.get_box() == AABB(Vector3(0, 0, 0), Vector3(1, 1, 1)));

	bounds.add_box(AABB(Vector3(2, 0, 0), Vector3(1, 1, 1)));
	CHECK(bounds.get_box().get_size().is_equal_approx(Vector3(3, 1, 1)));
}

TEST_CASE("[Editor] The focus distance fits the box with room to spare") {
	const AABB box(Vector3(-1, -1, -1), Vector3(2, 2, 2));
	const float radius = Math::sqrt(3.0f);
	const float expected = radius / Math::tan(Math::deg_to_rad(90.0f) * 0.5f) * 1.2f;
	CHECK(get_focus_distance(box, 90.0f, 0.05f, 4000.0f) == doctest::Approx(expected));
}

TEST_CASE("[Editor] The focus distance stays between the near and far planes") {
	const AABB tiny(Vector3(), Vector3(0.001f, 0.001f, 0.001f));
	CHECK(get_focus_distance(tiny, 70.0f, 0.5f, 100.0f) == doctest::Approx(1.0f));

	const AABB huge(Vector3(), Vector3(100000, 100000, 100000));
	CHECK(get_focus_distance(huge, 70.0f, 0.5f, 100.0f) == doctest::Approx(80.0f));
}

} //namespace TestEntityFocusRules

#endif // TOOLS_ENABLED

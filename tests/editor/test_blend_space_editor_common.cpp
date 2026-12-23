/**************************************************************************/
/*  test_blend_space_editor_common.cpp                                    */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_blend_space_editor_common)

#ifdef TOOLS_ENABLED

#include "editor/animation/animation_blend_space_editor_common.h"
#include "scene/animation/animation_blend_space_1d.h"

namespace TestBlendSpaceEditorCommon {

using namespace BlendSpaceEditing;

TEST_CASE("[Editor] A one axis view maps values to pixels and back") {
	View1D view;
	view.margin = 6;
	view.size = Size2(200, 100);
	view.min = -1;
	view.max = 3;

	CHECK(view.to_inner(-1) == doctest::Approx(0));
	CHECK(view.to_inner(0) == doctest::Approx(50));
	CHECK(view.to_value(6 + 50) == doctest::Approx(0));
	CHECK(view.to_value(6 + 200) == doctest::Approx(3));
}

TEST_CASE("[Editor] A two axis view flips the vertical axis") {
	View2D view;
	view.margin = Vector2(6, 6);
	view.size = Size2(100, 200);
	view.min = Vector2(-1, -1);
	view.max = Vector2(1, 1);

	CHECK(view.to_inner(Vector2(-1, 1)).is_equal_approx(Vector2(0, 0)));
	CHECK(view.to_control(Vector2(1, -1)).is_equal_approx(Vector2(106, 206)));
	CHECK(view.to_value(Vector2(56, 56)).is_equal_approx(Vector2(0, 0.5)));
}

TEST_CASE("[Editor] A dragged point snaps first and then stays in the space") {
	Bounds1D bounds;
	bounds.min = -1;
	bounds.max = 1;
	bounds.step = 0.3;
	CHECK(bounds.settle(0.4) == doctest::Approx(0.4));
	bounds.snapping = true;
	CHECK(bounds.settle(0.4) == doctest::Approx(0.3));
	CHECK(bounds.settle(5) == doctest::Approx(1));

	Bounds2D plane;
	plane.min = Vector2(-1, -1);
	plane.max = Vector2(1, 1);
	plane.step = Vector2(0.5, 0.5);
	plane.snapping = true;
	CHECK(plane.settle(Vector2(0.3, -4)).is_equal_approx(Vector2(0.5, -1)));
}

TEST_CASE("[Editor] Grid lines fall where the value enters another cell") {
	Vector<int> pixels;
	for_each_grid_line({ 0, 4, 40, 1 }, [&](int p_pixel) { pixels.push_back(p_pixel); });
	CHECK(pixels == Vector<int>({ 10, 20, 30, 40 }));

	pixels.clear();
	for_each_grid_line({ 0, 4, 0, 1 }, [&](int p_pixel) { pixels.push_back(p_pixel); });
	CHECK(pixels.is_empty());
}

TEST_CASE("[Editor] Labels are hit in point order and name editors stay inside") {
	const Vector<Rect2> rects = { Rect2(), Rect2(0, 0, 10, 10), Rect2(5, 5, 10, 10) };
	CHECK(first_rect_at(rects, Point2(7, 7)) == 1);
	CHECK(first_rect_at(rects, Point2(12, 12)) == 2);
	CHECK(first_rect_at(rects, Point2(50, 50)) == -1);

	CHECK(name_editor_left(100, 40, 200, 6) == doctest::Approx(80));
	CHECK(name_editor_left(8, 40, 200, 6) == doctest::Approx(6));
	CHECK(name_editor_left(198, 40, 200, 6) == doctest::Approx(154));
}

TEST_CASE("[Editor] A new point name gets the first free number") {
	Ref<AnimationNodeBlendSpace1D> space;
	space.instantiate();
	CHECK(unique_point_name(space, "Walk") == "Walk");

	Ref<AnimationNodeAnimation> node;
	node.instantiate();
	space->add_blend_point(node, 0, -1, "Walk");
	CHECK(unique_point_name(space, "Walk") == "Walk 2");
	space->add_blend_point(node, 1, -1, "Walk 2");
	CHECK(unique_point_name(space, "Walk") == "Walk 3");
}

} // namespace TestBlendSpaceEditorCommon

#endif // TOOLS_ENABLED

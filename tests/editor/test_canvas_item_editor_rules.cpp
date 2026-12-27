/**************************************************************************/
/*  test_canvas_item_editor_rules.cpp                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_canvas_item_editor_rules)

#ifdef TOOLS_ENABLED

#include "editor/scene/canvas_item_editor_rules.h"
#include "scene/ui/control.h"

namespace TestCanvasItemEditorRules {

using namespace CanvasItemEditorRules;
using Drag = CanvasItemManipulator;

TEST_CASE("[Editor][CanvasItem] Ruler steps stay inside the readable band") {
	for (const real_t zoom : { 0.01, 0.1, 0.5, 1.0, 2.0, 7.5, 64.0 }) {
		const real_t step = ruler_base_step(zoom, 1.0);
		CHECK(step * zoom >= 60);
		CHECK(step * zoom <= 100 * 5);
	}
}

TEST_CASE("[Editor][CanvasItem] A larger tick scale widens the ruler step") {
	CHECK(ruler_base_step(1.0, 1.0) == doctest::Approx(100));
	CHECK(ruler_base_step(1.0, 2.0) == doctest::Approx(500));
	CHECK(ruler_base_step(4.0, 1.0) == doctest::Approx(50));
}

TEST_CASE("[Editor][CanvasItem] Labels sit outside the point they describe") {
	const Size2 text(40, 10);
	CHECK(label_offset_for_side(SIDE_LEFT, text) == Vector2(-45, 5));
	CHECK(label_offset_for_side(SIDE_RIGHT, text) == Vector2(5, 5));
	CHECK(label_offset_for_side(SIDE_TOP, text) == Vector2(-20, -5));
	CHECK(label_offset_for_side(SIDE_BOTTOM, text) == Vector2(-20, 15));
}

TEST_CASE("[Editor][CanvasItem] Primary grid lines need a step above one") {
	CHECK_FALSE(is_primary_grid_line(10, 1));
	CHECK_FALSE(is_primary_grid_line(10, 0));
	CHECK(is_primary_grid_line(10, 5));
	CHECK(is_primary_grid_line(0, 5));
	CHECK_FALSE(is_primary_grid_line(11, 5));
	CHECK(is_primary_grid_line(-10, 5));
}

TEST_CASE("[Editor][CanvasItem] Lines through the view stop at its border") {
	const Size2 view(200, 100);

	Vector<Point2> vertical = line_through_view(Point2(30, 5), Point2(30, 40), view);
	REQUIRE(vertical.size() == 2);
	CHECK(vertical[0] == Point2(30, 0));
	CHECK(vertical[1] == Point2(30, 100));

	Vector<Point2> horizontal = line_through_view(Point2(5, 20), Point2(50, 20), view);
	REQUIRE(horizontal.size() == 2);
	CHECK(horizontal[0] == Point2(0, 20));
	CHECK(horizontal[1] == Point2(200, 20));

	// The diagonal through the origin leaves through the left edge and the bottom edge.
	Vector<Point2> diagonal = line_through_view(Point2(0, 0), Point2(10, 10), view);
	REQUIRE(diagonal.size() >= 2);
	CHECK(diagonal[0].is_equal_approx(Point2(0, 0)));
}

TEST_CASE("[Editor][CanvasItem] A line outside the view gives no points") {
	CHECK(line_through_view(Point2(500, 500), Point2(600, 800), Size2(200, 100)).size() < 2);
}

TEST_CASE("[Editor][CanvasItem] Anchor drags name their corner") {
	CHECK(dragged_anchor_corner(Drag::DRAG_ANCHOR_ALL) == 0);
	CHECK(dragged_anchor_corner(Drag::DRAG_ANCHOR_TOP_LEFT) == 0);
	CHECK(dragged_anchor_corner(Drag::DRAG_ANCHOR_TOP_RIGHT) == 1);
	CHECK(dragged_anchor_corner(Drag::DRAG_ANCHOR_BOTTOM_RIGHT) == 2);
	CHECK(dragged_anchor_corner(Drag::DRAG_ANCHOR_BOTTOM_LEFT) == 3);
	CHECK(dragged_anchor_corner(Drag::DRAG_MOVE) == -1);
}

TEST_CASE("[Editor][CanvasItem] Anchor handles cover one box and differ in mirroring") {
	const Point2 anchor(100, 50);
	const Size2 size(16, 12);
	const Rect2 plain = anchor_handle_rect(0, false, anchor, size);
	CHECK(plain == Rect2(Point2(84, 38), size));
	CHECK(anchor_handle_rect(1, false, anchor, size) == Rect2(Point2(100, 38), Size2(-16, 12)));
	CHECK(anchor_handle_rect(2, false, anchor, size) == Rect2(anchor, Size2(-16, -12)));
	CHECK(anchor_handle_rect(3, false, anchor, size) == Rect2(Point2(84, 50), Size2(16, -12)));
}

TEST_CASE("[Editor][CanvasItem] Right-to-left layouts swap the mirroring of neighboring corners") {
	const Point2 anchor(10, 20);
	const Size2 size(8, 8);
	CHECK(anchor_handle_rect(0, true, anchor, size) == anchor_handle_rect(1, false, anchor, size));
	CHECK(anchor_handle_rect(1, true, anchor, size) == anchor_handle_rect(0, false, anchor, size));
	CHECK(anchor_handle_rect(2, true, anchor, size) == anchor_handle_rect(3, false, anchor, size));
	CHECK(anchor_handle_rect(3, true, anchor, size) == anchor_handle_rect(2, false, anchor, size));
}

TEST_CASE("[Editor][CanvasItem] Corner drags change both sides they touch") {
	CHECK(drag_changes_side(Drag::DRAG_TOP_LEFT, SIDE_TOP));
	CHECK(drag_changes_side(Drag::DRAG_TOP_LEFT, SIDE_LEFT));
	CHECK_FALSE(drag_changes_side(Drag::DRAG_TOP_LEFT, SIDE_RIGHT));
	CHECK(drag_changes_side(Drag::DRAG_BOTTOM_RIGHT, SIDE_BOTTOM));
	CHECK(drag_changes_side(Drag::DRAG_BOTTOM_RIGHT, SIDE_RIGHT));
	CHECK(drag_changes_side(Drag::DRAG_RIGHT, SIDE_RIGHT));
	CHECK_FALSE(drag_changes_side(Drag::DRAG_RIGHT, SIDE_LEFT));
	CHECK_FALSE(drag_changes_side(Drag::DRAG_MOVE, SIDE_LEFT));
}

TEST_CASE("[Editor][CanvasItem] Moves and resizes keep the old outline, rotation only joins the wider set") {
	CHECK(drag_moves_or_resizes(Drag::DRAG_MOVE));
	CHECK(drag_moves_or_resizes(Drag::DRAG_BOTTOM_LEFT));
	CHECK_FALSE(drag_moves_or_resizes(Drag::DRAG_ROTATE));
	CHECK_FALSE(drag_moves_or_resizes(Drag::DRAG_SCALE_X));
	CHECK(drag_moves_resizes_or_rotates(Drag::DRAG_ROTATE));
	CHECK(drag_moves_resizes_or_rotates(Drag::DRAG_TOP));
	CHECK_FALSE(drag_moves_resizes_or_rotates(Drag::DRAG_NONE));
	CHECK_FALSE(drag_moves_resizes_or_rotates(Drag::DRAG_BOX_SELECTION));
}

TEST_CASE("[Editor][CanvasItem] Angle arcs hug the corners and stay inside the triangle") {
	const Vector2 end_to_begin(30, 40);
	const real_t horizontal = end_to_begin.angle();
	const AngleArcs arcs = angle_arcs(end_to_begin, horizontal, 50);
	CHECK(arcs.first_end - arcs.first_start == doctest::Approx(Math::PI / 2.0 - horizontal));
	CHECK(arcs.second_end - arcs.second_start == doctest::Approx(horizontal));
	CHECK(arcs.first_radius == doctest::Approx(5));
	CHECK(arcs.second_radius == doctest::Approx(5));
}

TEST_CASE("[Editor][CanvasItem] Arc radius is capped") {
	const AngleArcs arcs = angle_arcs(Vector2(1000, 1000), Math::PI / 4.0, 1414);
	CHECK(arcs.first_radius == doctest::Approx(50));
	CHECK(arcs.second_radius == doctest::Approx(50));
}

TEST_CASE("[Editor][CanvasItem] The drop heading follows the strongest kind") {
	CHECK(drop_heading(DROP_TEXTURE, 2) == DropHeading::MULTIPLE);
	CHECK(drop_heading(DROP_SCENE | DROP_AUDIO | DROP_TEXTURE, 1) == DropHeading::SCENE);
	CHECK(drop_heading(DROP_AUDIO | DROP_TEXTURE, 1) == DropHeading::AUDIO);
	CHECK(drop_heading(DROP_TEXTURE | DROP_MESH, 1) == DropHeading::TEXTURE);
	CHECK(drop_heading(DROP_MESH | DROP_SCRIPT, 1) == DropHeading::MESH);
	CHECK(drop_heading(DROP_SCRIPT, 1) == DropHeading::SCRIPT);
	CHECK(drop_heading(0, 1) == DropHeading::NONE);
}

TEST_CASE("[Editor][CanvasItem] The history buffer averages all samples and wraps") {
	double history[4] = { 0, 0, 0, 0 };
	int index = 0;
	CHECK(push_and_average(history, 4, index, 8) == doctest::Approx(2));
	CHECK(index == 1);
	CHECK(push_and_average(history, 4, index, 4) == doctest::Approx(3));
	CHECK(push_and_average(history, 4, index, 4) == doctest::Approx(4));
	CHECK(push_and_average(history, 4, index, 4) == doctest::Approx(5));
	CHECK(index == 0);
	// The oldest sample is overwritten once the buffer is full.
	CHECK(push_and_average(history, 4, index, 0) == doctest::Approx(3));
	CHECK(index == 1);
}

TEST_CASE("[Editor][CanvasItem] A scroll bar shows only when the canvas outgrows the view") {
	ScrollAxis axis;
	axis.area_start = -100;
	axis.area_size = 500;
	axis.view_size = 400;
	axis.view_offset = 0;
	axis.page = 100;
	CHECK_FALSE(scroll_range(axis, 0.5).needed);
	const ScrollRange range = scroll_range(axis, 1);
	CHECK(range.needed);
	CHECK(range.min == doctest::Approx(-100));
	CHECK(range.max == doctest::Approx(100));
	CHECK(range.page == doctest::Approx(100));
}

TEST_CASE("[Editor][CanvasItem] The scroll range grows to hold an offset outside the canvas") {
	ScrollAxis axis;
	axis.area_start = 0;
	axis.area_size = 1000;
	axis.view_size = 100;
	axis.page = 10;
	axis.view_offset = -50;
	CHECK(scroll_range(axis, 1).min == doctest::Approx(-50));
	axis.view_offset = 5000;
	CHECK(scroll_range(axis, 1).max == doctest::Approx(5010));
}

TEST_CASE("[Editor][CanvasItem] Only moves, resizes, scales and rotations key a track") {
	CHECK(key_channels_for_drag(Drag::DRAG_ROTATE).rotation);
	CHECK_FALSE(key_channels_for_drag(Drag::DRAG_ROTATE).location);
	CHECK(key_channels_for_drag(Drag::DRAG_MOVE_X).location);
	CHECK(key_channels_for_drag(Drag::DRAG_TOP_LEFT).scale);
	CHECK(key_channels_for_drag(Drag::DRAG_SCALE_Y).scale);
	CHECK_FALSE(key_channels_for_drag(Drag::DRAG_NONE).any());
	CHECK_FALSE(key_channels_for_drag(Drag::DRAG_BOX_SELECTION).any());
}

TEST_CASE("[Editor][CanvasItem] A drag names only the properties it changed") {
	Control *control = heap_new(Control);
	control->set_position(Point2(10, 20));
	control->set_size(Size2(100, 40));
	const Dictionary before = control->_edit_get_state();

	control->set_scale(Size2(2, 2));
	CHECK(keyable_changes(control, before) == Vector<StringName>{ "scale" });
	CHECK(control->get_scale() == Size2(2, 2));

	// A resize from the left moves the corner as well.
	control->set_scale(Size2(1, 1));
	control->set_position(Point2(0, 20));
	control->set_size(Size2(110, 40));
	CHECK(keyable_changes(control, before) == Vector<StringName>{ "position", "size" });

	heap_delete(control);
}

TEST_CASE("[Editor][CanvasItem] Framing keeps a ten percent margin on the tighter side") {
	CHECK(zoom_to_frame(Size2(800, 600), Size2(400, 100)) == doctest::Approx(1.8));
	CHECK(zoom_to_frame(Size2(800, 600), Size2(100, 400)) == doctest::Approx(1.35));
}

TEST_CASE("[Editor][CanvasItem] The view offset snaps to pixels only at a whole zoom") {
	const Vector2 offset(10.26, -3.74);
	CHECK(pixel_aligned_offset(offset, 1.5) == offset);
	const Vector2 snapped = pixel_aligned_offset(offset, 2);
	CHECK(snapped.x == doctest::Approx(10.5));
	CHECK(snapped.y == doctest::Approx(-3.5));
}

TEST_CASE("[Editor][CanvasItem] Lock buttons follow every selected canvas item") {
	CHECK_FALSE(summarize_lock_state(Vector<ItemMarks>()).has_item);
	CHECK_FALSE(summarize_lock_state(Vector<ItemMarks>()).all_locked);

	Vector<ItemMarks> items;
	items.push_back({ true, false });
	items.push_back({ true, true });
	LockSummary summary = summarize_lock_state(items);
	CHECK(summary.has_item);
	CHECK(summary.all_locked);
	CHECK_FALSE(summary.all_grouped);

	items.push_back({ false, true });
	summary = summarize_lock_state(items);
	CHECK_FALSE(summary.all_locked);
	CHECK_FALSE(summary.all_grouped);
}

} // namespace TestCanvasItemEditorRules

#endif // TOOLS_ENABLED

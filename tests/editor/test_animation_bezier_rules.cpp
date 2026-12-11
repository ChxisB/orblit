/**************************************************************************/
/*  test_animation_bezier_rules.cpp                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_bezier_rules)

#ifdef TOOLS_ENABLED

#include "editor/animation/animation_bezier_rules.h"

namespace TestAnimationBezierRules {

using namespace AnimationBezierRules;

CurveView make_view() {
	CurveView view;
	view.scroll = 2.0;
	view.scale = 50;
	view.name_limit = 100;
	view.height = 200;
	view.v_scroll = 10;
	view.v_zoom = 0.5;
	return view;
}

TEST_CASE("[Editor] The curve view maps keys to pixels and back") {
	const CurveView view = make_view();
	CHECK(view.get_x(2.0) == doctest::Approx(100.0));
	CHECK(view.get_x(4.0) == doctest::Approx(200.0));
	// The scrolled value sits in the middle of the area.
	CHECK(view.get_y(10) == doctest::Approx(100.0));
	CHECK(view.get_y(11) == doctest::Approx(98.0));

	for (const double time : { 0.0, 2.0, 3.5, 9.25 }) {
		CHECK(view.get_time(view.get_x(time)) == doctest::Approx(time));
	}
	for (const float value : { -5.0f, 10.0f, 42.5f }) {
		CHECK(view.get_value(view.get_y(value)) == doctest::Approx(value));
	}
}

TEST_CASE("[Editor] Without a drag the selected keys stay where they are") {
	const SelectionTransform none{};
	CHECK(none.map_time(1.5) == doctest::Approx(1.5));
	CHECK(none.map_value(-3) == doctest::Approx(-3));
}

TEST_CASE("[Editor] A move shifts time and value by the offset") {
	const SelectionTransform move = SelectionTransform::moved(Vector2(0.5, -2));
	CHECK(move.map_time(1.0) == doctest::Approx(1.5));
	CHECK(move.map_value(4) == doctest::Approx(2));
}

TEST_CASE("[Editor] A scale grows each axis around its pivot and then shifts it") {
	const SelectionTransform scale = SelectionTransform::scaled(Vector2(0.25, 0), Vector2(1, 10), Vector2(2, 0.5));
	// time 3: 3 + (-0.25 + (3 - 1) * (2 - 1))
	CHECK(scale.map_time(3.0) == doctest::Approx(4.75));
	// The pivot of a scale without an offset does not move.
	CHECK(scale.map_value(10) == doctest::Approx(10));
	// value 14: 14 + (14 - 10) * (0.5 - 1)
	CHECK(scale.map_value(14) == doctest::Approx(12));
}

TEST_CASE("[Editor] A line is cut to the visible columns") {
	const Segment inside = clip_segment(Vector2(20, 5), Vector2(80, 5), 10, 100);
	CHECK(inside.visible);
	CHECK(inside.from.x == doctest::Approx(20));
	CHECK(inside.to.x == doctest::Approx(80));

	const Segment crossing = clip_segment(Vector2(0, 0), Vector2(200, 100), 50, 150);
	CHECK(crossing.visible);
	CHECK(crossing.from.x == doctest::Approx(50));
	CHECK(crossing.from.y == doctest::Approx(25));
	CHECK(crossing.to.x == doctest::Approx(150));
	CHECK(crossing.to.y == doctest::Approx(75));
}

TEST_CASE("[Editor] A line that runs right to left is cut the same way") {
	const Segment cut = clip_segment(Vector2(200, 100), Vector2(0, 0), 50, 150);
	CHECK(cut.visible);
	CHECK(cut.from.x == doctest::Approx(50));
	CHECK(cut.to.x == doctest::Approx(150));
}

TEST_CASE("[Editor] Lines outside the columns and points are not drawn") {
	CHECK_FALSE(clip_segment(Vector2(0, 0), Vector2(5, 5), 10, 100).visible);
	CHECK_FALSE(clip_segment(Vector2(110, 0), Vector2(200, 5), 10, 100).visible);
	CHECK_FALSE(clip_segment(Vector2(50, 7), Vector2(50, 7), 10, 100).visible);
}

TEST_CASE("[Editor] A segment with its controls on a line has the height of that line") {
	const Vector2 start(0, 0);
	const Vector2 end(4, 8);
	// Controls a third of the way along the line keep the parameter proportional to time.
	const Vector2 out_control = start.lerp(end, 1.0 / 3.0);
	const Vector2 in_control = start.lerp(end, 2.0 / 3.0);

	for (const float time : { 0.5f, 1.0f, 2.0f, 3.5f }) {
		CHECK(get_segment_height(start, out_control, in_control, end, time) == doctest::Approx(time * 2).epsilon(0.001));
	}
}

TEST_CASE("[Editor] Guide lines are spaced by whole steps and never closer than the text needs") {
	for (const float zoom : { 0.01f, 0.5f, 1.0f, 30.0f }) {
		const GuideSpacing spacing = get_guide_spacing(20, zoom);
		CHECK(spacing.step > 0);
		CHECK(spacing.scale / zoom >= 40);
		const float steps = spacing.scale / spacing.step;
		CHECK(steps == doctest::Approx(Math::round(steps)).epsilon(0.001));
	}
}

TEST_CASE("[Editor] Vector components have fixed hues and other names are hashed") {
	CHECK(get_track_hue("position:x") == doctest::Approx(0));
	CHECK(get_track_hue("position:y") == doctest::Approx(0.33));
	CHECK(get_track_hue("position:z") == doctest::Approx(0.66));

	const float named = get_track_hue("modulate:a");
	CHECK(named >= 0);
	CHECK(named < 1);
	CHECK(get_track_hue("modulate:a") == named);
}

TEST_CASE("[Editor] The cursor follows the grabbed sides of the box") {
	CHECK(get_scaling_cursor(Vector2i(1, 1)) == CursorKind::FDIAG);
	CHECK(get_scaling_cursor(Vector2i(-1, -1)) == CursorKind::FDIAG);
	CHECK(get_scaling_cursor(Vector2i(1, -1)) == CursorKind::BDIAG);
	CHECK(get_scaling_cursor(Vector2i(-1, 1)) == CursorKind::BDIAG);
	CHECK(get_scaling_cursor(Vector2i(-1, 0)) == CursorKind::HORIZONTAL);
	CHECK(get_scaling_cursor(Vector2i(0, 1)) == CursorKind::VERTICAL);
	CHECK(get_scaling_cursor(Vector2i(0, 0)) == CursorKind::NONE);
}

TEST_CASE("[Editor] The cursor over the handle strip depends on the side it is on") {
	const Size2 box(100, 50);
	CHECK(get_hover_cursor(Vector2i(-3, -3), box) == CursorKind::FDIAG);
	CHECK(get_hover_cursor(Vector2i(105, 60), box) == CursorKind::FDIAG);
	CHECK(get_hover_cursor(Vector2i(-3, 60), box) == CursorKind::BDIAG);
	CHECK(get_hover_cursor(Vector2i(105, -3), box) == CursorKind::BDIAG);
	CHECK(get_hover_cursor(Vector2i(-3, 20), box) == CursorKind::HORIZONTAL);
	CHECK(get_hover_cursor(Vector2i(50, 60), box) == CursorKind::VERTICAL);
	CHECK(get_hover_cursor(Vector2i(50, 20), box) == CursorKind::MOVE);
}

TEST_CASE("[Editor] A press grabs the sides it is beyond, but only along an axis with some extent") {
	CHECK(get_grabbed_sides(Vector2i(-2, -2), Size2(100, 50)) == Vector2i(-1, -1));
	CHECK(get_grabbed_sides(Vector2i(100, 50), Size2(100, 50)) == Vector2i(1, 1));
	CHECK(get_grabbed_sides(Vector2i(40, 20), Size2(100, 50)) == Vector2i(0, 0));
	// A flat box has nothing to scale on the flat axis.
	CHECK(get_grabbed_sides(Vector2i(-2, -2), Size2(100, 0)) == Vector2i(-1, 0));
}

TEST_CASE("[Editor] The pointer is pulled toward the box by at most the handle length") {
	// Right side of a box from 100 to 200. The pointer is 30 beyond the fixed left edge.
	CHECK(pull_pointer_inside(130, 100, 100, 1, 1, 8) == doctest::Approx(122));
	// A small distance is pulled all the way.
	CHECK(pull_pointer_inside(104, 100, 100, 1, 1, 8) == doctest::Approx(100));
	// The left side measures from the right edge, in the other direction.
	CHECK(pull_pointer_inside(170, 100, 100, 1, -1, 8) == doctest::Approx(178));
	// Under a negative scale the fixed edge is the other one.
	CHECK(pull_pointer_inside(170, 100, 100, -1, 1, 8) == doctest::Approx(178));
}

TEST_CASE("[Editor] The scaled extent runs from the fixed edge to the pointer") {
	CHECK(get_scaled_extent(250, 100, 100, 1, 1) == doctest::Approx(150));
	CHECK(get_scaled_extent(50, 100, 100, 1, -1) == doctest::Approx(150));
	CHECK(get_scaled_extent(250, 100, 100, -1, 1) == doctest::Approx(-50));
	CHECK(get_scaled_extent(50, 100, 100, -1, -1) == doctest::Approx(-50));
}

TEST_CASE("[Editor] A scale step multiplies the scale and never reaches zero") {
	CHECK(get_next_scale(2, 150, 100) == doctest::Approx(3));
	CHECK(get_next_scale(1, 0, 100) > 0);
	CHECK(get_next_scale(1, 0, 100) < 0.001);
}

TEST_CASE("[Editor] Keys shift in time only after the pointer clears the pivot") {
	CHECK(get_time_shift(1.0, 1.0, 0.0, 0.0) == doctest::Approx(0));
	// Snapped back onto the pivot: no shift yet.
	CHECK(get_time_shift(1.0, 1.0, 0.2, 0.0) == doctest::Approx(0));
	CHECK(get_time_shift(1.0, 1.5, 0.4, 0.0) == doctest::Approx(0.5));
	CHECK(get_time_shift(1.0, 0.5, -0.4, 0.0) == doctest::Approx(-0.5));
	// Snapping went the wrong way for the pointer: still no shift.
	CHECK(get_time_shift(1.0, 1.5, -0.4, 0.0) == doctest::Approx(0));
	// A shift that already runs follows the snapped time back to the pivot.
	CHECK(get_time_shift(1.0, 1.0, 0.0, 0.5) == doctest::Approx(0));
	CHECK(get_time_shift(1.0, 0.75, 0.0, 0.5) == doctest::Approx(-0.25));
}

TEST_CASE("[Editor] The dominant axis of a drag is kept") {
	const Point2 origin(10, 10);
	CHECK(lock_to_dominant_axis(Point2(50, 15), origin) == Point2(50, 10));
	CHECK(lock_to_dominant_axis(Point2(15, 50), origin) == Point2(10, 50));
	CHECK(lock_to_dominant_axis(Point2(20, 20), origin) == Point2(10, 20));
}

TEST_CASE("[Editor] A mirrored key copies the moved handle against itself") {
	const Vector2 other = get_counter_handle(Vector2(2, 3), Vector2(9, 9), Animation::HANDLE_MODE_MIRRORED, 1);
	CHECK(other == Vector2(-2, -3));
}

TEST_CASE("[Editor] A balanced key keeps the length of the other handle") {
	const Vector2 other = get_counter_handle(Vector2(0, 2), Vector2(5, 0), Animation::HANDLE_MODE_BALANCED, 1);
	CHECK(other.x == doctest::Approx(0).epsilon(0.001));
	CHECK(other.y == doctest::Approx(-5));
}

TEST_CASE("[Editor] A balanced key measures lengths in pixels, so the view ratio matters") {
	// With a ratio of 2 the value axis counts half. The other handle (4, 0) is 4 long either way.
	const Vector2 other = get_counter_handle(Vector2(0, 2), Vector2(4, 0), Animation::HANDLE_MODE_BALANCED, 2);
	CHECK(other.x == doctest::Approx(0).epsilon(0.001));
	CHECK(other.y == doctest::Approx(-8));
}

TEST_CASE("[Editor] A free or linear key leaves the other handle alone") {
	CHECK(get_counter_handle(Vector2(2, 3), Vector2(9, 8), Animation::HANDLE_MODE_FREE, 1) == Vector2(9, 8));
	CHECK(get_counter_handle(Vector2(2, 3), Vector2(9, 8), Animation::HANDLE_MODE_LINEAR, 1) == Vector2(9, 8));
}

TEST_CASE("[Editor] Removing a track drops its index and moves later ones up") {
	HashSet<int> indices;
	indices.insert(0);
	indices.insert(2);
	indices.insert(3);
	indices.insert(5);

	const HashSet<int> after = get_indices_after_removal(indices, 2);
	CHECK(after.size() == 3);
	CHECK(after.has(0));
	CHECK(after.has(2));
	CHECK(after.has(4));
	CHECK_FALSE(after.has(5));
}

TEST_CASE("[Editor] A range of values is fitted to most of the area") {
	const VerticalFit fit = get_vertical_fit(-2, 6, 360);
	CHECK(fit.changes_zoom);
	CHECK(fit.scroll == doctest::Approx(2));
	CHECK(fit.zoom == doctest::Approx(8.0 / 324.0));
}

TEST_CASE("[Editor] A flat range of values only scrolls") {
	const VerticalFit fit = get_vertical_fit(3, 3, 360);
	CHECK_FALSE(fit.changes_zoom);
	CHECK(fit.scroll == doctest::Approx(3));
}

TEST_CASE("[Editor] Focusing a time range leaves some room before it") {
	const FocusRange range = get_focus_range(10, 20, 1000);
	// The padding is a tenth of the width and half of it goes before the range.
	CHECK(range.start_time < 10);
	CHECK(range.start_time > 9);
	CHECK(range.zoom_step > 0);
	// Zooming to a range that starts near zero never scrolls before zero.
	CHECK(get_focus_range(0, 5, 1000).start_time == doctest::Approx(0));
}

TEST_CASE("[Editor] Key extents track the lowest and highest time and value") {
	KeyExtents extents;
	extents.include(2, 5);
	extents.include(1, 9);
	extents.include_value(-4);
	CHECK(extents.min_time == doctest::Approx(1));
	CHECK(extents.max_time == doctest::Approx(2));
	CHECK(extents.min_value == doctest::Approx(-4));
	CHECK(extents.max_value == doctest::Approx(9));
}

} // namespace TestAnimationBezierRules

#endif // TOOLS_ENABLED

/**************************************************************************/
/*  test_animation_state_machine_rules.cpp                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_state_machine_rules)

#ifdef TOOLS_ENABLED

#include "editor/animation/animation_state_machine_rules.h"

namespace TestAnimationStateMachineRules {

using namespace StateMachineRules;

TransitionLine make_line(const char *in_from, const char *in_to, const Vector2 &in_start, const Vector2 &in_end, float in_width = 10) {
	TransitionLine line;
	line.from_node = in_from;
	line.to_node = in_to;
	line.from = in_start;
	line.to = in_end;
	line.width = in_width;
	return line;
}

NodeRect make_rect(const char *in_name, const Rect2 &in_area) {
	NodeRect rect;
	rect.node_name = in_name;
	rect.node = in_area;
	return rect;
}

TEST_CASE("[Editor] Node names may not be empty or hold a dot or a slash") {
	CHECK(is_valid_node_name("Run"));
	CHECK(is_valid_node_name("Run 2"));
	CHECK_FALSE(is_valid_node_name(""));
	CHECK_FALSE(is_valid_node_name("Run.Fast"));
	CHECK_FALSE(is_valid_node_name("Run/Fast"));
}

TEST_CASE("[Editor] A free name counts up from two") {
	const HashSet<String> taken = { "Walk", "Walk 2" };
	const auto is_taken = [&](const String &in_name) { return taken.has(in_name); };
	CHECK(unused_name("Walk", is_taken) == "Walk 3");
	CHECK(unused_name("Idle", is_taken) == "Idle");
}

TEST_CASE("[Editor] Renaming to a taken name picks the next free one unless the node already owns it") {
	const HashSet<String> taken = { "Walk", "Walk 2" };
	const auto is_taken = [&](const String &in_name) { return taken.has(in_name); };
	CHECK(rename_target("Idle", "Run", is_taken) == "Idle");
	CHECK(rename_target("Walk", "Run", is_taken) == "Walk 3");
	// The node called "Walk 2" keeps its name when asked for "Walk", the first free slot it holds.
	CHECK(rename_target("Walk", "Walk 2", is_taken).is_empty());
	CHECK(rename_target("Walk", "Walk", is_taken).is_empty());
}

TEST_CASE("[Editor] Moving one end of a transition keeps the other end") {
	const Link old_link{ "A", "B" };
	const Link moved_start = relinked(old_link, "C", true);
	CHECK(moved_start.from == StringName("C"));
	CHECK(moved_start.to == StringName("B"));
	const Link moved_end = relinked(old_link, "C", false);
	CHECK(moved_end.from == StringName("A"));
	CHECK(moved_end.to == StringName("C"));
}

TEST_CASE("[Editor] A new transition cannot enter Start, leave End or repeat one") {
	CHECK(judge_new_link({ "A", SCENE_NAME(Start) }, false) == LinkVerdict::TO_START);
	CHECK(judge_new_link({ SCENE_NAME(End), "A" }, false) == LinkVerdict::FROM_END);
	CHECK(judge_new_link({ "A", "B" }, true) == LinkVerdict::EXISTS);
	CHECK(judge_new_link({ "A", "B" }, false) == LinkVerdict::VALID);
}

TEST_CASE("[Editor] Reconnecting an end is checked in a fixed order") {
	const Link old_link{ "A", "B" };
	CHECK(judge_relink(old_link, { "A", "B" }, true) == LinkVerdict::UNCHANGED);
	CHECK(judge_relink(old_link, { "C", "C" }, false) == LinkVerdict::SELF);
	CHECK(judge_relink(old_link, { "A", SCENE_NAME(Start) }, false) == LinkVerdict::TO_START);
	CHECK(judge_relink(old_link, { SCENE_NAME(End), "B" }, false) == LinkVerdict::FROM_END);
	CHECK(judge_relink(old_link, { "A", "C" }, true) == LinkVerdict::EXISTS);
	CHECK(judge_relink(old_link, { "A", "C" }, false) == LinkVerdict::VALID);
}

TEST_CASE("[Editor] The box drawn last is hit first") {
	Vector<NodeRect> rects;
	rects.push_back(make_rect("Under", Rect2(0, 0, 100, 100)));
	rects.push_back(make_rect("Over", Rect2(50, 50, 100, 100)));

	CHECK(topmost_node(rects, Point2(60, 60)) == 1);
	CHECK(topmost_node(rects, Point2(10, 10)) == 0);
	CHECK(topmost_node(rects, Point2(500, 500)) == -1);
	CHECK(topmost_node(rects, Point2(60, 60), "Over") == 0);
	CHECK(index_of_node(rects, "Over") == 1);
	CHECK(index_of_node(rects, "Missing") == -1);
}

TEST_CASE("[Editor] A click selects the transition under it") {
	Vector<TransitionLine> lines;
	lines.push_back(make_line("A", "B", Vector2(0, 0), Vector2(100, 0)));
	lines.push_back(make_line("C", "D", Vector2(0, 50), Vector2(100, 50)));

	CHECK(pick_transition(lines, Point2(50, 3)) == 0);
	CHECK(pick_transition(lines, Point2(50, 48)) == 1);
	CHECK(pick_transition(lines, Point2(50, 25)) == -1);
}

TEST_CASE("[Editor] The nearer of two hit transitions is selected") {
	Vector<TransitionLine> lines;
	lines.push_back(make_line("A", "B", Vector2(0, 6), Vector2(100, 6)));
	lines.push_back(make_line("C", "D", Vector2(0, 1), Vector2(100, 1)));
	CHECK(pick_transition(lines, Point2(50, 0)) == 1);
}

TEST_CASE("[Editor] Transitions about as close are told apart by their midpoints") {
	Vector<TransitionLine> lines;
	lines.push_back(make_line("A", "B", Vector2(0, 0), Vector2(100, 0)));
	lines.push_back(make_line("C", "D", Vector2(40, 0.5), Vector2(60, 0.5)));
	// The long line is 0.4 away, the short one 0.1. Both are within two pixels of each other.
	CHECK(pick_transition(lines, Point2(50, 0.4)) == 1);
	// Near the long line's midpoint but off the short line's, the long line wins.
	CHECK(pick_transition(lines, Point2(50, -0.4)) == 0);
}

TEST_CASE("[Editor] Hovering a line end highlights that end, hovering the line sets the tooltip") {
	Vector<TransitionLine> lines;
	lines.push_back(make_line("A", "B", Vector2(0, 0), Vector2(100, 0)));

	const LineHover at_start = hover_on_lines(lines, Point2(5, 2));
	CHECK(at_start.tooltip_line == 0);
	CHECK(at_start.highlight_line == 0);
	CHECK(at_start.highlight_start);

	const LineHover at_end = hover_on_lines(lines, Point2(95, 2));
	CHECK(at_end.highlight_line == 0);
	CHECK_FALSE(at_end.highlight_start);

	const LineHover middle = hover_on_lines(lines, Point2(50, 2));
	CHECK(middle.tooltip_line == 0);
	CHECK(middle.highlight_line == -1);

	const LineHover away = hover_on_lines(lines, Point2(50, 30));
	CHECK(away.tooltip_line == -1);
	CHECK(away.highlight_line == -1);
}

TEST_CASE("[Editor] A dragged node snaps to a neighbor within five pixels") {
	AxisSnap snap;
	snap.offer("Near", 100, 103);
	CHECK(snap.peer == StringName("Near"));
	CHECK(snap.shift == doctest::Approx(3));

	snap.offer("Far", 100, 130);
	CHECK(snap.peer == StringName("Near"));
	CHECK(snap.shift == doctest::Approx(3));

	snap.offer("Nearer", 100, 101);
	CHECK(snap.peer == StringName("Nearer"));
	CHECK(snap.best == doctest::Approx(1));
	CHECK(snap.shift == doctest::Approx(1));
}

TEST_CASE("[Editor] A box select flips the boxes it covers") {
	CHECK(selected_after_box(true, false));
	CHECK_FALSE(selected_after_box(true, true));
	CHECK(selected_after_box(false, true));
	CHECK_FALSE(selected_after_box(false, false));

	const Rect2 span = span_between(Point2(30, 40), Point2(10, 60));
	CHECK(span.position == Point2(10, 40));
	CHECK(span.size == Size2(20, 20));
}

TEST_CASE("[Editor] The selection tells what is picked and clears in parts") {
	Selection selection;
	CHECK_FALSE(selection.has_any());
	CHECK(selection.picks_nothing());

	selection.node = "A";
	CHECK(selection.has_any());
	// A node name left over from a box select does not count as a pick.
	CHECK(selection.picks_nothing());

	selection.transition_from = "A";
	CHECK_FALSE(selection.has_transition_pair());
	selection.transition_to = "B";
	selection.transition_index = 2;
	CHECK(selection.has_transition_pair());

	selection.drop_transition();
	CHECK(selection.transition_from == StringName());
	CHECK(selection.transition_index == -1);
	CHECK(selection.node == StringName("A"));

	selection.nodes.insert("A");
	selection.connected.insert("B");
	selection.drop_all();
	CHECK(selection.node == StringName());
	CHECK(selection.nodes.is_empty());
	CHECK(selection.connected.is_empty());
}

TEST_CASE("[Editor] A picked transition keeps its pair at full brightness") {
	Selection selection;
	selection.transition_from = "A";
	selection.transition_to = "B";

	CHECK(line_opacity(selection, make_line("A", "B", Vector2(), Vector2())) == doctest::Approx(1.0));
	CHECK(line_opacity(selection, make_line("B", "A", Vector2(), Vector2())) == doctest::Approx(1.0));
	CHECK(line_opacity(selection, make_line("A", "C", Vector2(), Vector2())) == doctest::Approx(0.2));
	CHECK(node_opacity(selection, "B") == doctest::Approx(1.0));
	CHECK(node_opacity(selection, "C") == doctest::Approx(0.2));
}

TEST_CASE("[Editor] A picked node dims everything but its own transitions and neighbors") {
	Selection selection;
	selection.node = "A";
	selection.connected.insert("A");
	selection.connected.insert("B");

	CHECK(line_opacity(selection, make_line("A", "B", Vector2(), Vector2())) == doctest::Approx(1.0));
	CHECK(line_opacity(selection, make_line("C", "A", Vector2(), Vector2())) == doctest::Approx(1.0));
	CHECK(line_opacity(selection, make_line("B", "C", Vector2(), Vector2())) == doctest::Approx(0.2));
	CHECK(node_opacity(selection, "B") == doctest::Approx(1.0));
	CHECK(node_opacity(selection, "C") == doctest::Approx(0.2));
}

TEST_CASE("[Editor] Nothing is dimmed without a pick") {
	const Selection selection;
	CHECK(line_opacity(selection, make_line("A", "B", Vector2(), Vector2())) == doctest::Approx(1.0));
	CHECK(node_opacity(selection, "A") == doctest::Approx(1.0));
}

TEST_CASE("[Editor] A transition is on the travel path when the path steps along it") {
	Vector<StringName> path;
	path.push_back("B");
	path.push_back("C");

	CHECK(is_travel_step(path, "A", "A", "B"));
	CHECK(is_travel_step(path, "A", "B", "C"));
	CHECK_FALSE(is_travel_step(path, "A", "C", "D"));
	CHECK_FALSE(is_travel_step(path, "A", "B", "A"));
	CHECK_FALSE(is_travel_step(Vector<StringName>(), "A", "A", "B"));
}

TEST_CASE("[Editor] The graph is redrawn for playback changes but not for play position alone") {
	PlaybackSample seen;
	PlaybackSample now;
	CHECK_FALSE(now.needs_redraw_after(seen));

	now.play_pos = 3.0f;
	now.length = 4.0f;
	CHECK_FALSE(now.needs_redraw_after(seen));

	now.current = "Run";
	CHECK(now.needs_redraw_after(seen));
	seen = now;
	CHECK_FALSE(now.needs_redraw_after(seen));

	now.fading_pos = 0.5f;
	CHECK(now.needs_redraw_after(seen));
	seen = now;

	now.travel_path.push_back("Jump");
	CHECK(now.needs_redraw_after(seen));
	CHECK(same_names(now.travel_path, now.travel_path));
	CHECK_FALSE(same_names(now.travel_path, seen.travel_path));
}

TEST_CASE("[Editor] A line start is moved out of the box it begins in") {
	Vector2 from(5, 5);
	trim_start_inside(from, Vector2(100, 5), Rect2(0, 0, 10, 10));
	CHECK(from == Vector2(10, 5));

	Vector2 outside(20, 5);
	trim_start_inside(outside, Vector2(100, 5), Rect2(0, 0, 10, 10));
	CHECK(outside == Vector2(20, 5));
}

TEST_CASE("[Editor] A line end is moved out of the box it ends in") {
	Vector2 to(8, 5);
	trim_end_inside(Vector2(0, 5), to, Rect2(5, 0, 10, 10));
	CHECK(to == Vector2(4, 5));

	Vector2 same(8, 5);
	trim_end_inside(Vector2(8, 5), same, Rect2(5, 0, 10, 10));
	CHECK(same == Vector2(8, 5));
}

TEST_CASE("[Editor] Opposite transitions are drawn in separate lanes") {
	const Vector2 a(0, 0);
	const Vector2 b(10, 0);
	const Vector2 forward = opposite_lane_shift(a, b, 6);
	const Vector2 backward = opposite_lane_shift(b, a, 6);

	CHECK(forward.length() == doctest::Approx(6));
	CHECK(forward.dot(b - a) == doctest::Approx(0));
	CHECK(forward.distance_to(-backward) == doctest::Approx(0));
}

TEST_CASE("[Editor] The line end glow is a fifth of the line, at most twenty pixels") {
	CHECK(endpoint_reach(Vector2(0, 0), Vector2(100, 0)) == doctest::Approx(20));
	CHECK(endpoint_reach(Vector2(0, 0), Vector2(50, 0)) == doctest::Approx(10));
	CHECK(endpoint_reach(Vector2(0, 0), Vector2(500, 0)) == doctest::Approx(20));

	const Glow at_start = endpoint_glow(Vector2(0, 0), Vector2(100, 0), true);
	CHECK(at_start.start == Vector2(0, 0));
	CHECK(at_start.end.distance_to(Vector2(20, 0)) == doctest::Approx(0));

	const Glow at_end = endpoint_glow(Vector2(0, 0), Vector2(100, 0), false);
	CHECK(at_end.start.distance_to(Vector2(80, 0)) == doctest::Approx(0));
	CHECK(at_end.end == Vector2(100, 0));
}

TEST_CASE("[Editor] The arrow icon depends on the switch mode and auto advance") {
	CHECK(arrow_icon_index(AnimationNodeStateMachineTransition::SWITCH_MODE_IMMEDIATE, false, 6) == 0);
	CHECK(arrow_icon_index(AnimationNodeStateMachineTransition::SWITCH_MODE_SYNC, false, 6) == 1);
	CHECK(arrow_icon_index(AnimationNodeStateMachineTransition::SWITCH_MODE_SYNC, true, 6) == 4);
}

TEST_CASE("[Editor] The scroll range leaves a view of room around the boxes") {
	const Rect2 range = padded_scroll_range(Rect2(10, 20, 100, 50), Size2(200, 100));
	CHECK(range.position == Point2(-190, -80));
	CHECK(range.size == Size2(500, 250));
}

TEST_CASE("[Editor] Scaling the alpha leaves the color alone") {
	const Color faded = with_alpha_scaled(Color(1, 0.5, 0.25, 0.5), 0.5f);
	CHECK(faded.r == doctest::Approx(1));
	CHECK(faded.g == doctest::Approx(0.5));
	CHECK(faded.b == doctest::Approx(0.25));
	CHECK(faded.a == doctest::Approx(0.25));
}

TEST_CASE("[Editor] Transitions and boxes have readable texts") {
	CHECK(arrow_text("Idle", "Run") == String(U"Idle → Run"));
	CHECK(node_tooltip("Walk", NodeArea::NONE) == "Walk");
	CHECK(node_tooltip("Walk", NodeArea::PLAY).contains("Walk"));
	CHECK(node_tooltip("Walk", NodeArea::EDIT).contains("Walk"));
	CHECK(node_tooltip("Walk", NodeArea::PLAY) != node_tooltip("Walk", NodeArea::EDIT));
}

TEST_CASE("[Editor] The progress line runs from the play icon to the last part of the box") {
	NodeRect rect;
	rect.node = Rect2(0, 0, 200, 56);
	rect.play = Rect2(10, 20, 16, 16);
	rect.name = Rect2(30, 20, 60, 16);

	const ProgressLine without_edit = progress_span(rect);
	CHECK(without_edit.from == Vector2(10, 46));
	CHECK(without_edit.to == Vector2(90, 46));

	rect.edit = Rect2(150, 20, 16, 16);
	CHECK(progress_span(rect).to == Vector2(166, 46));
}

TEST_CASE("[Editor] Play progress stays between zero and one") {
	CHECK(progress_ratio(5, 10) == doctest::Approx(0.5));
	CHECK(progress_ratio(-1, 10) == doctest::Approx(0));
	CHECK(progress_ratio(20, 10) == doctest::Approx(1));
	CHECK(progress_ratio(3, 0) == doctest::Approx(1));
}

} // namespace TestAnimationStateMachineRules

#endif // TOOLS_ENABLED

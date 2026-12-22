/**************************************************************************/
/*  animation_state_machine_rules.cpp                                     */

#include "animation_state_machine_rules.h"

#include "core/math/geometry_planar.h"
#include "core/math/math_funcs.h"
#include "scene/scene_string_names.h"

namespace StateMachineRules {

namespace {

// Midpoint distance breaks the tie, so the line whose center is nearest the click wins.
int nearest_midpoint(const Vector<TransitionLine> &in_lines, const Vector<int> &in_candidates, const Point2 &in_point, int in_fallback) {
	int winner = in_fallback;
	float winner_distance = 1e20;
	for (const int candidate : in_candidates) {
		const Vector2 middle = (in_lines[candidate].from + in_lines[candidate].to) / 2.0;
		const float distance = middle.distance_to(in_point);
		if (distance < winner_distance) {
			winner_distance = distance;
			winner = candidate;
		}
	}
	return winner;
}

float distance_to_line(const TransitionLine &in_line, const Point2 &in_point) {
	return Geometry2D::get_closest_point_to_segment(in_point, in_line.from, in_line.to).distance_to(in_point);
}

} // namespace

bool Selection::has_any() const {
	return node != StringName() || !nodes.is_empty() || transition_to != StringName() || transition_from != StringName();
}

bool Selection::picks_nothing() const {
	return nodes.is_empty() && transition_from == StringName() && transition_to == StringName();
}

bool Selection::has_transition_pair() const {
	return transition_from != StringName() && transition_to != StringName();
}

void Selection::drop_transition() {
	transition_from = StringName();
	transition_to = StringName();
	transition_index = -1;
}

void Selection::drop_all() {
	drop_transition();
	node = StringName();
	nodes.clear();
	connected.clear();
}

bool is_valid_node_name(const String &in_name) {
	return !in_name.is_empty() && !in_name.contains_char('.') && !in_name.contains_char('/');
}

Link relinked(const Link &in_old, const StringName &in_target, bool in_moves_start) {
	return in_moves_start ? Link{ in_target, in_old.to } : Link{ in_old.from, in_target };
}

LinkVerdict judge_new_link(const Link &in_link, bool in_exists) {
	if (in_link.to == SCENE_NAME(Start)) {
		return LinkVerdict::TO_START;
	}
	if (in_link.from == SCENE_NAME(End)) {
		return LinkVerdict::FROM_END;
	}
	return in_exists ? LinkVerdict::EXISTS : LinkVerdict::VALID;
}

LinkVerdict judge_relink(const Link &in_old, const Link &in_new, bool in_new_exists) {
	if (in_new.from == in_old.from && in_new.to == in_old.to) {
		return LinkVerdict::UNCHANGED;
	}
	if (in_new.from == in_new.to) {
		return LinkVerdict::SELF;
	}
	return judge_new_link(in_new, in_new_exists);
}

int index_of_node(const Vector<NodeRect> &in_rects, const StringName &in_name) {
	for (int i = 0; i < in_rects.size(); i++) {
		if (in_rects[i].node_name == in_name) {
			return i;
		}
	}
	return -1;
}

int topmost_node(const Vector<NodeRect> &in_rects, const Point2 &in_point, const StringName &in_skip) {
	for (int i = in_rects.size() - 1; i >= 0; i--) {
		if (in_rects[i].node_name != in_skip && in_rects[i].node.has_point(in_point)) {
			return i;
		}
	}
	return -1;
}

int pick_transition(const Vector<TransitionLine> &in_lines, const Point2 &in_point) {
	int closest = -1;
	float closest_distance = 1e20;
	Vector<int> candidates;

	for (int i = 0; i < in_lines.size(); i++) {
		const float distance = distance_to_line(in_lines[i], in_point);
		if (distance > in_lines[i].width) {
			continue;
		}
		if (Math::abs(distance - closest_distance) < 2.0) {
			candidates.push_back(i);
		} else if (distance < closest_distance) {
			closest_distance = distance;
			closest = i;
			candidates.clear();
			candidates.push_back(i);
		}
	}

	return candidates.size() > 1 ? nearest_midpoint(in_lines, candidates, in_point, closest) : closest;
}

LineHover hover_on_lines(const Vector<TransitionLine> &in_lines, const Point2 &in_point) {
	LineHover hover;
	float tooltip_distance = 1e20;
	float highlight_distance = 1e20;

	for (int i = 0; i < in_lines.size(); i++) {
		const TransitionLine &line = in_lines[i];
		const float distance = distance_to_line(line, in_point);
		if (distance > line.width) {
			continue;
		}
		if (distance < tooltip_distance) {
			tooltip_distance = distance;
			hover.tooltip_line = i;
		}

		const float reach = endpoint_reach(line.from, line.to);
		const float to_start = in_point.distance_to(line.from);
		const float to_end = in_point.distance_to(line.to);
		const bool near_start = to_start <= reach;
		const bool near_end = to_end <= reach;
		if ((near_start || near_end) && distance < highlight_distance) {
			highlight_distance = distance;
			hover.highlight_line = i;
			hover.highlight_start = near_start && (to_start < to_end || !near_end);
		}
	}
	return hover;
}

void AxisSnap::offer(const StringName &in_peer, float in_current, float in_other, float &io_offset) {
	const float distance = Math::abs(in_other - in_current);
	if (distance < MIN(5.0f, best)) {
		io_offset -= in_current - in_other;
		best = distance;
		peer = in_peer;
	}
}

bool selected_after_box(bool in_in_box, bool in_was_selected) {
	return in_in_box != in_was_selected;
}

Rect2 span_between(const Point2 &in_first, const Point2 &in_second) {
	return Rect2(in_first.min(in_second), (in_first - in_second).abs());
}

float line_opacity(const Selection &in_selection, const TransitionLine &in_line) {
	if (in_selection.has_transition_pair()) {
		const bool forward = in_line.from_node == in_selection.transition_from && in_line.to_node == in_selection.transition_to;
		const bool backward = in_line.from_node == in_selection.transition_to && in_line.to_node == in_selection.transition_from;
		return (forward || backward) ? 1.0 : 0.2;
	}
	if (in_selection.connected.is_empty() || !in_selection.connected.has(in_selection.node)) {
		return 1.0;
	}
	const bool touches_node = in_line.from_node == in_selection.node || in_line.to_node == in_selection.node;
	return touches_node ? 1.0 : 0.2;
}

float node_opacity(const Selection &in_selection, const StringName &in_name) {
	if (in_selection.has_transition_pair()) {
		return (in_name == in_selection.transition_from || in_name == in_selection.transition_to) ? 1.0 : 0.2;
	}
	return (!in_selection.connected.is_empty() && !in_selection.connected.has(in_name)) ? 0.2 : 1.0;
}

bool is_travel_step(const Vector<StringName> &in_path, const StringName &in_current, const StringName &in_from, const StringName &in_to) {
	if (in_path.is_empty()) {
		return false;
	}
	if (in_current == in_from && in_path[0] == in_to) {
		return true;
	}
	for (int i = 0; i + 1 < in_path.size(); i++) {
		if (in_path[i] == in_from && in_path[i + 1] == in_to) {
			return true;
		}
	}
	return false;
}

bool same_names(const Vector<StringName> &in_first, const Vector<StringName> &in_second) {
	if (in_first.size() != in_second.size()) {
		return false;
	}
	for (int i = 0; i < in_first.size(); i++) {
		if (in_first[i] != in_second[i]) {
			return false;
		}
	}
	return true;
}

void trim_start_inside(Vector2 &io_from, const Vector2 &in_to, const Rect2 &in_rect) {
	if (in_to == io_from) {
		return;
	}
	const Vector2 step = (in_to - io_from).normalized();
	while (in_rect.has_point(io_from)) {
		io_from += step;
	}
}

void trim_end_inside(const Vector2 &in_from, Vector2 &io_to, const Rect2 &in_rect) {
	if (io_to == in_from) {
		return;
	}
	const Vector2 step = (io_to - in_from).normalized();
	while (in_rect.has_point(io_to)) {
		io_to -= step;
	}
}

Vector2 opposite_lane_shift(const Vector2 &in_from, const Vector2 &in_to, float in_width) {
	return -(in_from - in_to).normalized().orthogonal() * in_width;
}

float endpoint_reach(const Vector2 &in_from, const Vector2 &in_to) {
	return MIN(20.0f, in_from.distance_to(in_to) * 0.2f);
}

Glow endpoint_glow(const Vector2 &in_from, const Vector2 &in_to, bool in_at_start) {
	const Vector2 along = (in_to - in_from).normalized() * endpoint_reach(in_from, in_to);
	if (in_at_start) {
		return { in_from, in_from + along };
	}
	return { in_to - along, in_to };
}

int arrow_icon_index(AnimationNodeStateMachineTransition::SwitchMode in_mode, bool in_auto_advance, int in_icon_count) {
	return in_mode + (in_auto_advance ? in_icon_count / 2 : 0);
}

Rect2 padded_scroll_range(const Rect2 &in_boxes, const Size2 &in_view) {
	return Rect2(in_boxes.position - in_view, in_boxes.size + in_view * 2.0);
}

Color with_alpha_scaled(const Color &in_color, float in_factor) {
	Color scaled = in_color;
	scaled.a *= in_factor;
	return scaled;
}

bool PlaybackSample::needs_redraw_after(const PlaybackSample &in_seen) const {
	return !same_names(travel_path, in_seen.travel_path) || playing != in_seen.playing || current != in_seen.current || fading_from != in_seen.fading_from || fading_time != in_seen.fading_time || fading_pos != in_seen.fading_pos;
}

PlaybackSample sample_playback(const Ref<AnimationNodeStateMachinePlayback> &in_playback) {
	PlaybackSample sample;
	if (in_playback.is_null()) {
		return sample;
	}
	sample.travel_path = in_playback->get_travel_path();
	sample.playing = in_playback->is_playing();
	sample.current = in_playback->get_current_node();
	sample.fading_from = in_playback->get_fading_from_node();
	sample.play_pos = in_playback->get_current_play_pos();
	sample.length = in_playback->get_current_length();
	sample.fade_from_pos = in_playback->get_fading_from_play_pos();
	sample.fade_from_length = in_playback->get_fading_from_length();
	sample.fading_time = in_playback->get_fading_time();
	sample.fading_pos = in_playback->get_fading_pos();
	return sample;
}

float progress_ratio(float in_pos, float in_length) {
	const float length = MAX(0.0001, in_length);
	return CLAMP(in_pos, 0, length) / length;
}

String arrow_text(const StringName &in_from, const StringName &in_to) {
	return String(in_from) + U" → " + in_to;
}

String node_tooltip(const StringName &in_name, NodeArea in_area) {
	switch (in_area) {
		case NodeArea::PLAY:
			return vformat(TTR("Play/Travel to %s."), in_name);
		case NodeArea::EDIT:
			return vformat(TTR("Open %s in editor."), in_name);
		case NodeArea::NONE:
			break;
	}
	return in_name;
}

ProgressLine progress_span(const NodeRect &in_rect) {
	ProgressLine span;
	span.from.x = in_rect.play.position.x;
	span.from.y = (in_rect.play.position.y + in_rect.play.size.y + in_rect.node.position.y + in_rect.node.size.y) * 0.5;
	span.to.x = in_rect.edit.size.x ? in_rect.edit.position.x + in_rect.edit.size.x : in_rect.name.position.x + in_rect.name.size.x;
	span.to.y = span.from.y;
	return span;
}

} // namespace StateMachineRules

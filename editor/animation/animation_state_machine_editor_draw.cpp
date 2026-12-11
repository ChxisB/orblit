/**************************************************************************/
/*  animation_state_machine_editor_draw.cpp                               */

#include "editor/animation/animation_state_machine_editor.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/option_button.h"

Vector2 AnimationNodeStateMachineEditor::_canvas_position(const StringName &in_node, const Vector2 &in_extra) const {
	return (state_machine->get_node_position(in_node) * EDSCALE) + in_extra - state_machine->get_graph_offset() * EDSCALE;
}

Vector2 AnimationNodeStateMachineEditor::_drag_shift(const StringName &in_node) const {
	return (drag.moving && selection.nodes.has(in_node)) ? drag.offset : Vector2();
}

void AnimationNodeStateMachineEditor::_draw_graph() {
	AnimationTree *tree = AnimationTreeEditor::get_singleton()->get_animation_tree();
	if (!tree) {
		return;
	}

	PlayState play;
	_read_play_state(tree, play);

	if (canvas.area->has_focus(true)) {
		canvas.area->draw_rect(Rect2(Point2(), canvas.area->get_size()), theme_cache.focus_color, false);
	}

	_draw_snap_guides();
	const Rect2 occupied = _layout_nodes();
	_draw_pending_link();
	_layout_transitions(play, tree);
	_draw_transitions();
	_draw_nodes(play);

	if (box.active) {
		canvas.area->draw_rect(box.rect, Color(0.7, 0.7, 1.0, 0.3));
	}

	_sync_scroll_bars(occupied);
	canvas.play_pos->queue_redraw();
}

void AnimationNodeStateMachineEditor::_read_play_state(AnimationTree *in_tree, PlayState &out_state) const {
	Ref<AnimationNodeStateMachinePlayback> playback = _playback_of(in_tree);
	if (playback.is_null()) {
		return;
	}
	out_state.playing = playback->is_playing();
	out_state.current = playback->get_current_node();
	out_state.blend_from = playback->get_fading_from_node();
	out_state.travel_path = playback->get_travel_path();
}

void AnimationNodeStateMachineEditor::_draw_snap_guides() {
	if (!drag.moving) {
		return;
	}

	const Vector2 origin = _canvas_position(selection.node, drag.offset);
	const StringName peers[] = { drag.snap_x, drag.snap_y };
	for (const StringName &peer : peers) {
		if (peer != StringName()) {
			canvas.area->draw_line(origin, _canvas_position(peer), theme_cache.guideline_color, 2);
		}
	}
}

Rect2 AnimationNodeStateMachineEditor::_layout_nodes() {
	const int spacing = 3 * EDSCALE;
	AnimationTreeEditor *tree_editor = AnimationTreeEditor::get_singleton();
	node_rects.clear();
	Rect2 occupied;

	for (const StringName &name : state_machine->get_node_list()) {
		NodeRect rect;
		rect.node_name = name;
		rect.title_width = theme_cache.title_font->get_string_size(String(name), HORIZONTAL_ALIGNMENT_LEFT, -1, theme_cache.title_font_size).width;
		rect.can_edit = tree_editor->can_edit(state_machine->get_node(name));

		const bool selected = selection.nodes.has(name);
		Size2 size = (selected ? theme_cache.frame_selected : theme_cache.frame)->get_minimum_size();
		size.width += rect.title_width;
		size.height += MAX(theme_cache.title_font->get_height(theme_cache.title_font_size), theme_cache.icon_node_play->get_height());
		size.width += spacing + theme_cache.icon_node_play->get_width();
		if (rect.can_edit) {
			size.width += spacing + theme_cache.icon_node_edit->get_width();
		}

		Vector2 center = state_machine->get_node_position(name) * EDSCALE;
		if (selected && drag.moving) {
			center += drag.offset;
		}
		center -= size / 2;

		rect.node = Rect2(center.floor(), size);
		occupied = occupied.merge(rect.node);
		// The scroll offset only moves what is drawn, not the extent the scroll bars cover.
		rect.node.position -= state_machine->get_graph_offset() * EDSCALE;
		node_rects.push_back(rect);
	}
	return occupied;
}

void AnimationNodeStateMachineEditor::_draw_pending_link() {
	if (!link.active) {
		return;
	}

	Vector2 start = _canvas_position(link.from);
	Vector2 end = link.to_node != StringName() ? _canvas_position(link.to_node) : link.to;
	for (const NodeRect &rect : node_rects) {
		if (rect.node_name == link.from) {
			StateMachineRules::trim_start_inside(start, end, rect.node);
		}
		if (rect.node_name == link.to_node) {
			StateMachineRules::trim_end_inside(start, end, rect.node);
		}
	}

	LinkStyle style;
	style.mode = AnimationNodeStateMachineTransition::SwitchMode(tools.switch_mode->get_selected());
	_draw_link(start, end, style);
}

void AnimationNodeStateMachineEditor::_layout_transitions(const PlayState &in_play, AnimationTree *in_tree) {
	transition_lines.clear();
	for (int i = 0; i < state_machine->get_transition_count(); i++) {
		_add_line(_make_line(i, in_play, in_tree));
	}
}

AnimationNodeStateMachineEditor::TransitionLine AnimationNodeStateMachineEditor::_make_line(int in_index, const PlayState &in_play, AnimationTree *in_tree) const {
	TransitionLine line;
	line.transition_index = in_index;
	line.from_node = state_machine->get_transition_from(in_index);
	line.to_node = state_machine->get_transition_to(in_index);
	line.from = _canvas_position(line.from_node, _drag_shift(line.from_node));
	line.to = _canvas_position(line.to_node, _drag_shift(line.to_node));

	Ref<AnimationNodeStateMachineTransition> transition = state_machine->get_transition(in_index);
	const AnimationNodeStateMachineTransition::AdvanceMode advance = transition->get_advance_mode();
	line.disabled = advance == AnimationNodeStateMachineTransition::ADVANCE_MODE_DISABLED;
	line.auto_advance = advance == AnimationNodeStateMachineTransition::ADVANCE_MODE_AUTO;
	line.advance_condition_name = transition->get_advance_condition_name();
	line.mode = transition->get_switch_mode();
	line.width = int(theme_cache.arrow_icons[0]->get_height() * 0.8);
	line.is_across_group = state_machine->is_transition_across_group(in_index);

	if (state_machine->has_transition(line.to_node, line.from_node)) {
		const Vector2 lane = StateMachineRules::opposite_lane_shift(line.from, line.to, line.width);
		line.from += lane;
		line.to += lane;
	}
	_fit_line_to_boxes(line);

	line.selected = selection.transition_from == line.from_node && selection.transition_to == line.to_node;
	if (in_play.blend_from == line.from_node && in_play.current == line.to_node) {
		line.travel = true;
		line.fade_ratio = MIN(1.0, watch.now.fading_pos / watch.now.fading_time);
	}
	line.travel = line.travel || StateMachineRules::is_travel_step(in_play.travel_path, in_play.current, line.from_node, line.to_node);

	const String condition_path = AnimationTreeEditor::get_singleton()->get_base_path() + String(line.advance_condition_name);
	if (line.advance_condition_name != StringName() && bool(in_tree->get(condition_path))) {
		line.advance_condition_state = true;
		line.auto_advance = true;
	}
	return line;
}

void AnimationNodeStateMachineEditor::_fit_line_to_boxes(TransitionLine &io_line) const {
	for (const NodeRect &rect : node_rects) {
		if (rect.node_name == io_line.from_node) {
			StateMachineRules::trim_start_inside(io_line.from, io_line.to, rect.node);
		}
		if (rect.node_name == io_line.to_node) {
			StateMachineRules::trim_end_inside(io_line.from, io_line.to, rect.node);
		}
	}
}

void AnimationNodeStateMachineEditor::_add_line(const TransitionLine &in_line) {
	TransitionLine added = in_line;
	// Only the first of several lines between the same nodes is drawn. It is disabled only if all are.
	for (int i = 0; i < transition_lines.size(); i++) {
		if (transition_lines[i].from_node == added.from_node && transition_lines[i].to_node == added.to_node) {
			added.hidden = true;
			transition_lines.write[i].disabled = transition_lines[i].disabled && added.disabled;
		}
	}
	transition_lines.push_back(added);
}

void AnimationNodeStateMachineEditor::_draw_transitions() {
	for (int i = 0; i < transition_lines.size(); i++) {
		const TransitionLine &line = transition_lines[i];
		if (relink.active && i == relink.index) {
			_draw_dragged_link(line);
		} else if (!line.hidden) {
			LinkStyle style;
			style.mode = line.mode;
			style.enabled = !line.disabled;
			style.selected = line.selected;
			style.travel = line.travel;
			style.fade_ratio = line.fade_ratio;
			style.auto_advance = line.auto_advance;
			style.across_group = line.is_across_group;
			style.opacity = StateMachineRules::line_opacity(selection, line);
			style.glow = relink.hover_index == i;
			style.glow_at_start = relink.hover_start;
			_draw_link(line.from, line.to, style);
		}
	}
}

void AnimationNodeStateMachineEditor::_trim_dragged_link(Vector2 &io_start, Vector2 &io_end) const {
	// The end that moves is trimmed at the box it hovers over and the fixed end at its own box.
	if (relink.anchor_rect >= 0) {
		const Rect2 &anchor = node_rects[relink.anchor_rect].node;
		if (relink.moves_start) {
			StateMachineRules::trim_end_inside(io_start, io_end, anchor);
		} else {
			StateMachineRules::trim_start_inside(io_start, io_end, anchor);
		}
	}
	if (relink.target_rect >= 0) {
		const Rect2 &target = node_rects[relink.target_rect].node;
		if (relink.moves_start) {
			StateMachineRules::trim_start_inside(io_start, io_end, target);
		} else {
			StateMachineRules::trim_end_inside(io_start, io_end, target);
		}
	}
}

void AnimationNodeStateMachineEditor::_draw_dragged_link(const TransitionLine &in_line) {
	Vector2 start;
	Vector2 end;
	if (relink.moves_start) {
		start = relink.pos;
		end = _canvas_position(in_line.to_node);
	} else {
		start = _canvas_position(in_line.from_node);
		end = relink.pos;
	}

	// Dropping an end on the node at its other end would make a loop, so no line is shown.
	const StringName &fixed_end = relink.moves_start ? in_line.to_node : in_line.from_node;
	if (relink.target == fixed_end) {
		return;
	}

	_trim_dragged_link(start, end);

	LinkStyle style;
	style.mode = in_line.mode;
	style.enabled = !in_line.disabled;
	style.auto_advance = in_line.auto_advance;
	style.across_group = in_line.is_across_group;
	style.opacity = 0.8f;
	_draw_link(start, end, style);
}

void AnimationNodeStateMachineEditor::_draw_nodes(const PlayState &in_play) {
	for (int i = 0; i < node_rects.size(); i++) {
		_draw_node(i, in_play);
	}
}

void AnimationNodeStateMachineEditor::_draw_node(int in_index, const PlayState &in_play) {
	NodeRect &rect = node_rects.write[in_index];
	const bool selected = selection.nodes.has(rect.node_name);
	const Ref<StyleBox> &frame = selected ? theme_cache.frame_selected : theme_cache.frame;
	const float opacity = StateMachineRules::node_opacity(selection, rect.node_name);

	_draw_node_frames(rect, frame, selected, opacity, in_play);
	_draw_node_parts(rect, frame, opacity);
}

void AnimationNodeStateMachineEditor::_draw_node_frames(const NodeRect &in_rect, const Ref<StyleBox> &in_frame, bool in_selected, float in_opacity, const PlayState &in_play) {
	const StringName &name = in_rect.node_name;
	auto overlay = [&](const Ref<StyleBox> &in_style) {
		canvas.area->draw_style_box(_faded_style(in_style, in_opacity), in_rect.node);
	};

	overlay(in_frame);
	if (!in_selected && SCENE_NAME(Start) == name) {
		overlay(theme_cache.frame_start);
	}
	if (!in_selected && SCENE_NAME(End) == name) {
		overlay(theme_cache.frame_end);
	}
	if (in_play.playing && (in_play.blend_from == name || in_play.current == name || in_play.travel_path.has(name))) {
		overlay(theme_cache.frame_playing);
	}
}

void AnimationNodeStateMachineEditor::_draw_node_parts(NodeRect &io_rect, const Ref<StyleBox> &in_frame, float in_opacity) {
	const int spacing = 3 * EDSCALE;
	const int height = io_rect.node.size.height;
	const Color tint = Color(1, 1, 1, in_opacity);
	const Ref<Font> &font = theme_cache.title_font;
	const int font_size = theme_cache.title_font_size;
	const bool hovered_here = hover.name == io_rect.node_name;

	Vector2 cursor = io_rect.node.position;
	cursor.x += in_frame->get_offset().x;

	io_rect.play.position = cursor + Vector2(0, (height - theme_cache.icon_node_play->get_height()) / 2).floor();
	io_rect.play.size = theme_cache.icon_node_play->get_size();
	_draw_hoverable_icon(theme_cache.icon_node_play, io_rect.play.position, hovered_here && hover.area == NodeArea::PLAY, tint);
	cursor.x += spacing + theme_cache.icon_node_play->get_width();

	const float font_height = font->get_height(font_size);
	io_rect.name.position = cursor + Vector2(0, (height - font_height) / 2).floor();
	io_rect.name.size = Vector2(io_rect.title_width, font_height);
	canvas.area->draw_string(font, io_rect.name.position + Vector2(0, font->get_ascent(font_size)), String(io_rect.node_name), HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, StateMachineRules::with_alpha_scaled(theme_cache.title_color, in_opacity));
	cursor.x += io_rect.title_width + spacing;

	if (io_rect.can_edit) {
		io_rect.edit.position = cursor + Vector2(0, (height - theme_cache.icon_node_edit->get_height()) / 2).floor();
		io_rect.edit.size = theme_cache.icon_node_edit->get_size();
		_draw_hoverable_icon(theme_cache.icon_node_edit, io_rect.edit.position, hovered_here && hover.area == NodeArea::EDIT, tint);
	}
}

void AnimationNodeStateMachineEditor::_draw_hoverable_icon(const Ref<Texture2D> &in_icon, const Point2 &in_position, bool in_hovered, const Color &in_modulate) {
	canvas.area->draw_texture(in_icon, in_position, in_hovered ? theme_cache.glow_color * in_modulate : in_modulate);
}

void AnimationNodeStateMachineEditor::_sync_scroll_bars(const Rect2 &in_range) {
	const Size2 view = canvas.area->get_size();
	const Rect2 padded = StateMachineRules::padded_scroll_range(in_range, view);
	const Vector2 offset = state_machine->get_graph_offset();

	updating = true;
	canvas.h_bar->set_min(padded.position.x);
	canvas.h_bar->set_max(padded.position.x + padded.size.x);
	canvas.h_bar->set_page(view.x);
	canvas.h_bar->set_value(offset.x);

	canvas.v_bar->set_min(padded.position.y);
	canvas.v_bar->set_max(padded.position.y + padded.size.y);
	canvas.v_bar->set_page(view.y);
	canvas.v_bar->set_value(offset.y);
	updating = false;
}

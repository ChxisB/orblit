/**************************************************************************/
/*  animation_state_machine_editor_input.cpp                              */

#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/animation/animation_state_machine_editor.h"
#include "editor/editor_node.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/viewport.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/option_button.h"

void AnimationNodeStateMachineEditor::_on_gui_input(const Ref<InputEvent> &in_event) {
	AnimationTree *tree = AnimationTreeEditor::get_singleton()->get_animation_tree();
	if (!tree) {
		return;
	}

	String node_directory;
	Ref<AnimationNodeStateMachinePlayback> playback = tree->get(_get_root_playback_path(node_directory));
	if (playback.is_null()) {
		return;
	}

	// The event kinds exclude each other, so at most one branch has work to do.
	Ref<InputEventKey> key = in_event;
	Ref<InputEventMouseButton> button = in_event;
	Ref<InputEventMouseMotion> motion = in_event;
	Ref<InputEventPanGesture> gesture = in_event;
	if (key.is_valid()) {
		_on_key(key);
	} else if (button.is_valid()) {
		_on_button(button, playback, node_directory);
	} else if (motion.is_valid()) {
		_on_motion(motion);
	} else if (gesture.is_valid()) {
		_on_pan_gesture(gesture);
	}
}

void AnimationNodeStateMachineEditor::_on_key(const Ref<InputEventKey> &in_key) {
	const bool delete_pressed = tools.select->is_pressed() && in_key->is_pressed() && in_key->get_keycode() == Key::KEY_DELETE && !in_key->is_echo();
	if (!delete_pressed || !selection.has_any()) {
		return;
	}
	if (!read_only) {
		_erase_selected();
	}
	accept_event();
}

void AnimationNodeStateMachineEditor::_on_pan_gesture(const Ref<InputEventPanGesture> &in_gesture) {
	const Vector2 delta = in_gesture->get_delta();
	canvas.h_bar->set_value(canvas.h_bar->get_value() + delta.x);
	canvas.v_bar->set_value(canvas.v_bar->get_value() + delta.y);
}

// A handler named `_try_` returns true when it took the click, as the steps below used to end the
// whole event handler with an early return.
void AnimationNodeStateMachineEditor::_on_button(const Ref<InputEventMouseButton> &in_button, const Ref<AnimationNodeStateMachinePlayback> &in_playback, const String &in_directory) {
	_open_add_menu_on_click(in_button);
	if (_try_press_select(in_button, in_playback, in_directory)) {
		return;
	}
	_release_node_drag(in_button);
	if (_try_press_connect(in_button)) {
		return;
	}
	_release_connect(in_button);
	if (_try_press_relink(in_button) || _try_release_relink(in_button)) {
		return;
	}
	_press_box(in_button);
	_release_box(in_button);
	_click_node(in_button);
}

void AnimationNodeStateMachineEditor::_open_add_menu_on_click(const Ref<InputEventMouseButton> &in_button) {
	const MouseButton which = in_button->get_button_index();
	const bool select_menu = tools.select->is_pressed() && which == MouseButton::RIGHT;
	const bool create_menu = tools.create->is_pressed() && which == MouseButton::LEFT;
	if (read_only || !in_button->is_pressed() || box.active || link.active || !(select_menu || create_menu)) {
		return;
	}
	link.from = StringName();
	_open_menu(in_button->get_position());
}

bool AnimationNodeStateMachineEditor::_try_press_select(const Ref<InputEventMouseButton> &in_button, const Ref<AnimationNodeStateMachinePlayback> &in_playback, const String &in_directory) {
	const bool plain_left_press = in_button->is_pressed() && in_button->get_button_index() == MouseButton::LEFT && !in_button->is_shift_pressed() && !in_button->is_command_or_control_pressed();
	if (!plain_left_press || !tools.select->is_pressed()) {
		return false;
	}

	selection.drop_transition();
	selection.node = StringName();
	selection.connected.clear();

	const Point2 point = in_button->get_position();
	if (_try_press_node_part(point, in_playback, in_directory)) {
		return true;
	}

	_pick_transition_at(point);
	if (selection.node.is_empty() && selection.transition_index == -1) {
		EditorNode::get_singleton()->push_item(state_machine.ptr(), "", true);
	}
	canvas.area->queue_redraw();
	_update_mode();
	return false;
}

bool AnimationNodeStateMachineEditor::_try_press_node_part(const Point2 &in_point, const Ref<AnimationNodeStateMachinePlayback> &in_playback, const String &in_directory) {
	for (int i = node_rects.size() - 1; i >= 0; i--) {
		const NodeRect &rect = node_rects[i];
		if (rect.play.has_point(in_point)) {
			const String target = in_directory + String(rect.node_name);
			if (tools.play_mode->get_selected() == 1 || !in_playback->is_playing()) {
				in_playback->start(target);
			} else {
				in_playback->travel(target);
			}
			canvas.area->queue_redraw();
			return true;
		}
		if (!read_only && rect.name.has_point(in_point) && state_machine->can_edit_node(rect.node_name)) {
			_begin_rename(rect);
			return true;
		}
		if (rect.edit.has_point(in_point)) {
			member_callable(this, &AnimationNodeStateMachineEditor::_open_editor).call_deferred(rect.node_name);
			return true;
		}
		if (rect.node.has_point(in_point)) {
			_pick_node_for_drag(rect, in_point);
			return true;
		}
	}
	return false;
}

void AnimationNodeStateMachineEditor::_begin_rename(const NodeRect &in_rect) {
	// The popup grows by the field's own padding so the text stays where the title was.
	Ref<StyleBox> field_style = popups.rename_field->get_theme_stylebox(CoreStringName(normal));
	Rect2 field_rect = in_rect.name;
	field_rect.position -= field_style->get_offset();
	field_rect.size += field_style->get_minimum_size();

	popups.rename->set_position(canvas.area->get_screen_position() + field_rect.position);
	popups.rename->set_size(field_rect.size);
	popups.rename_field->set_text(in_rect.node_name);
	popups.rename->popup();
	popups.rename_field->grab_focus();
	popups.rename_field->select_all();

	prev_name = in_rect.node_name;
}

void AnimationNodeStateMachineEditor::_pick_node_for_drag(const NodeRect &in_rect, const Point2 &in_point) {
	selection.node = in_rect.node_name;
	if (!selection.nodes.has(selection.node)) {
		selection.nodes.clear();
	}
	selection.nodes.insert(selection.node);
	_update_connected_nodes(selection.node);

	EditorNode::get_singleton()->push_item(state_machine->get_node(selection.node).ptr(), "", true);
	canvas.area->queue_redraw();
	_arm_node_drag(in_point);
	_update_mode();
}

void AnimationNodeStateMachineEditor::_arm_node_drag(const Point2 &in_point) {
	drag.armed = true;
	drag.moving = false;
	drag.from = in_point;
	drag.snap_x = StringName();
	drag.snap_y = StringName();
}

void AnimationNodeStateMachineEditor::_pick_transition_at(const Point2 &in_point) {
	const int picked = StateMachineRules::pick_transition(transition_lines, in_point);
	if (picked >= 0) {
		_choose_transition(transition_lines[picked].from_node, transition_lines[picked].to_node);
	}
}

void AnimationNodeStateMachineEditor::_release_node_drag(const Ref<InputEventMouseButton> &in_button) {
	if (!drag.armed || in_button->get_button_index() != MouseButton::LEFT || in_button->is_pressed()) {
		return;
	}
	if (drag.moving) {
		_commit_node_move();
	}
	drag.snap_x = StringName();
	drag.snap_y = StringName();
	drag.armed = false;
	drag.moving = false;
	canvas.area->queue_redraw();
}

bool AnimationNodeStateMachineEditor::_try_press_connect(const Ref<InputEventMouseButton> &in_button) {
	const bool wants_link = (tools.select->is_pressed() && in_button->is_shift_pressed()) || tools.connect->is_pressed();
	if (!wants_link || in_button->get_button_index() != MouseButton::LEFT || !in_button->is_pressed()) {
		return false;
	}

	const int hit = StateMachineRules::topmost_node(node_rects, in_button->get_position());
	if (hit < 0) {
		return false;
	}
	link.active = true;
	link.follows_cursor = true;
	link.from = node_rects[hit].node_name;
	link.to = in_button->get_position();
	link.to_node = StringName();
	return true;
}

void AnimationNodeStateMachineEditor::_release_connect(const Ref<InputEventMouseButton> &in_button) {
	if (!link.active || in_button->get_button_index() != MouseButton::LEFT || in_button->is_pressed()) {
		return;
	}

	if (link.to_node == StringName()) {
		_open_menu(in_button->get_position());
	} else {
		Ref<AnimationNodeStateMachine> target_machine = state_machine->get_node(link.to_node);
		if (state_machine->has_transition(link.from, link.to_node) && state_machine->can_edit_node(link.to_node) && target_machine.is_null()) {
			EditorNode::get_singleton()->show_warning(TTR("Transition exists!"));
			link.active = false;
		} else {
			_add_transition();
		}
	}
	link.to_node = StringName();
	link.follows_cursor = false;
	canvas.area->queue_redraw();
}

bool AnimationNodeStateMachineEditor::_try_press_relink(const Ref<InputEventMouseButton> &in_button) {
	const bool left_press_on_end = in_button->is_pressed() && tools.select->is_pressed() && in_button->get_button_index() == MouseButton::LEFT;
	if (!left_press_on_end || relink.hover_index < 0 || read_only) {
		return false;
	}

	relink.active = true;
	relink.index = relink.hover_index;
	relink.moves_start = relink.hover_start;
	relink.pos = in_button->get_position();
	relink.target = StringName();

	const TransitionLine &line = transition_lines[relink.index];
	relink.anchor_rect = StateMachineRules::index_of_node(node_rects, relink.moves_start ? line.to_node : line.from_node);

	selection.drop_all();
	canvas.area->queue_redraw();
	return true;
}

bool AnimationNodeStateMachineEditor::_try_release_relink(const Ref<InputEventMouseButton> &in_button) {
	if (!relink.active || in_button->get_button_index() != MouseButton::LEFT || in_button->is_pressed()) {
		return false;
	}

	if (relink.target != StringName()) {
		const Link old_link{ state_machine->get_transition_from(relink.index), state_machine->get_transition_to(relink.index) };
		const Link new_link = StateMachineRules::relinked(old_link, relink.target, relink.moves_start);
		const StateMachineRules::LinkVerdict verdict = StateMachineRules::judge_relink(old_link, new_link, state_machine->has_transition(new_link.from, new_link.to));
		switch (verdict) {
			case StateMachineRules::LinkVerdict::UNCHANGED:
				break;
			case StateMachineRules::LinkVerdict::VALID:
				_reconnect_transition();
				break;
			case StateMachineRules::LinkVerdict::EXISTS:
				EditorNode::get_singleton()->show_warning(vformat(TTR("Transition from \"%s\" to \"%s\" already exists!"), new_link.from, new_link.to));
				break;
			default:
				_warn_about_link(verdict);
				break;
		}
	}

	relink.active = false;
	relink.index = -1;
	relink.moves_start = false;
	relink.target = StringName();
	canvas.area->queue_redraw();
	return true;
}

void AnimationNodeStateMachineEditor::_press_box(const Ref<InputEventMouseButton> &in_button) {
	if (!in_button->is_pressed() || in_button->get_button_index() != MouseButton::LEFT || !tools.select->is_pressed()) {
		return;
	}

	box.active = true;
	box.from = box.to = canvas.area->get_local_mouse_position();
	box.rect = StateMachineRules::span_between(box.from, box.to);

	if (in_button->is_command_or_control_pressed() || in_button->is_shift_pressed()) {
		box.before = selection.nodes;
	} else {
		selection.nodes.clear();
		box.before.clear();
	}
}

void AnimationNodeStateMachineEditor::_release_box(const Ref<InputEventMouseButton> &in_button) {
	if (!box.active || in_button->get_button_index() != MouseButton::LEFT || in_button->is_pressed()) {
		return;
	}
	box.active = false;
	canvas.area->queue_redraw();
	_update_mode();
}

void AnimationNodeStateMachineEditor::_toggle_clicked(const StringName &in_name, bool in_additive) {
	if (selection.nodes.has(in_name) && in_additive) {
		selection.nodes.erase(in_name);
	} else {
		if (!in_additive) {
			selection.nodes.clear();
		}
		selection.nodes.insert(in_name);
	}
	selection.node = in_name;
}

void AnimationNodeStateMachineEditor::_click_node(const Ref<InputEventMouseButton> &in_button) {
	if (!in_button->is_pressed() || in_button->get_button_index() != MouseButton::LEFT) {
		return;
	}

	const Point2 point = in_button->get_position();
	const int hit = StateMachineRules::topmost_node(node_rects, point);
	const StringName clicked = hit >= 0 ? node_rects[hit].node_name : StringName();

	if (clicked == StringName()) {
		selection.nodes.clear();
		selection.node = StringName();
	} else {
		_toggle_clicked(clicked, in_button->is_shift_pressed());
	}

	_update_connected_nodes(selection.node);
	canvas.area->queue_redraw();
	_update_mode();

	if (clicked != StringName()) {
		EditorNode::get_singleton()->push_item(state_machine->get_node(clicked).ptr(), "", true);
		_arm_node_drag(point);
	}
}

void AnimationNodeStateMachineEditor::_on_motion(const Ref<InputEventMouseMotion> &in_motion) {
	if (in_motion->get_button_mask().has_flag(MouseButtonMask::MIDDLE)) {
		// The scroll values are in unscaled units and the mouse moves in pixels.
		const Vector2 relative = in_motion->get_relative() / EDSCALE;
		canvas.h_bar->set_value(canvas.h_bar->get_value() - relative.x);
		canvas.v_bar->set_value(canvas.v_bar->get_value() - relative.y);
	}

	if (_try_track_connect(in_motion)) {
		return;
	}
	if (relink.active && !read_only) {
		_track_relink(in_motion);
		return;
	}
	if (drag.armed && !read_only) {
		_track_node_drag(in_motion);
	}
	if (box.active) {
		_track_box();
	}
	_track_hover(in_motion->get_position());
}

bool AnimationNodeStateMachineEditor::_try_track_connect(const Ref<InputEventMouseMotion> &in_motion) {
	if (!link.active || !link.follows_cursor || read_only) {
		return false;
	}

	link.to = in_motion->get_position();
	link.to_node = StringName();
	canvas.area->queue_redraw();

	const int hit = StateMachineRules::topmost_node(node_rects, link.to, link.from);
	if (hit < 0) {
		return false;
	}
	link.to_node = node_rects[hit].node_name;
	return true;
}

void AnimationNodeStateMachineEditor::_track_relink(const Ref<InputEventMouseMotion> &in_motion) {
	relink.pos = in_motion->get_position();
	relink.target_rect = StateMachineRules::topmost_node(node_rects, relink.pos);
	relink.target = relink.target_rect >= 0 ? node_rects[relink.target_rect].node_name : StringName();
	canvas.area->queue_redraw();
}

void AnimationNodeStateMachineEditor::_track_node_drag(const Ref<InputEventMouseMotion> &in_motion) {
	drag.moving = true;
	drag.offset = in_motion->get_position() - drag.from;

	const Vector2 dragged_at = state_machine->get_node_position(selection.node) + drag.offset / EDSCALE;
	StateMachineRules::AxisSnap snap_x;
	StateMachineRules::AxisSnap snap_y;
	for (const StringName &peer : state_machine->get_node_list()) {
		if (peer == selection.node) {
			continue;
		}
		const Vector2 peer_at = state_machine->get_node_position(peer);
		snap_x.offer(peer, dragged_at.x, peer_at.x);
		snap_y.offer(peer, dragged_at.y, peer_at.y);
	}
	// The shift is in graph units and the offset is in screen pixels.
	drag.offset += Vector2(snap_x.shift, snap_y.shift) * EDSCALE;
	drag.snap_x = snap_x.peer;
	drag.snap_y = snap_y.peer;

	canvas.area->queue_redraw();
}

void AnimationNodeStateMachineEditor::_track_box() {
	box.to = canvas.area->get_local_mouse_position();
	box.rect = StateMachineRules::span_between(box.from, box.to);

	for (const NodeRect &rect : node_rects) {
		const bool covered = rect.node.intersects(box.rect);
		if (StateMachineRules::selected_after_box(covered, box.before.has(rect.node_name))) {
			selection.nodes.insert(rect.node_name);
		} else {
			selection.nodes.erase(rect.node_name);
		}
	}
	canvas.area->queue_redraw();
}

void AnimationNodeStateMachineEditor::_track_hover(const Point2 &in_point) {
	_update_node_hover(in_point);

	if (StateMachineRules::topmost_node(node_rects, in_point) >= 0) {
		_forget_line_hover();
		canvas.area->set_tooltip_text("");
		return;
	}
	if (tools.select->is_pressed()) {
		_update_line_hover(in_point);
	}
}

void AnimationNodeStateMachineEditor::_update_node_hover(const Point2 &in_point) {
	NodeHover found;
	if (tools.select->is_pressed()) {
		for (int i = node_rects.size() - 1; i >= 0; i--) {
			const NodeRect &rect = node_rects[i];
			// The start and end boxes have no parts to act on.
			if (!state_machine->can_edit_node(rect.node_name) || !rect.node.has_point(in_point)) {
				continue;
			}
			found.name = rect.node_name;
			found.area = rect.play.has_point(in_point) ? NodeArea::PLAY : (rect.edit.has_point(in_point) ? NodeArea::EDIT : NodeArea::NONE);
			break;
		}
	}

	if (found.name != hover.name || found.area != hover.area) {
		hover = found;
		canvas.area->queue_redraw();
	}
}

void AnimationNodeStateMachineEditor::_forget_line_hover() {
	if (relink.hover_index == -1) {
		return;
	}
	relink.hover_index = -1;
	relink.hover_start = false;
	canvas.area->queue_redraw();
}

void AnimationNodeStateMachineEditor::_update_line_hover(const Point2 &in_point) {
	const StateMachineRules::LineHover over = StateMachineRules::hover_on_lines(transition_lines, in_point);

	if (relink.hover_index != over.highlight_line || relink.hover_start != over.highlight_start) {
		relink.hover_index = over.highlight_line;
		relink.hover_start = over.highlight_start;
		canvas.area->queue_redraw();
	}

	if (over.tooltip_line < 0) {
		canvas.area->set_tooltip_text("");
		return;
	}
	const TransitionLine &line = transition_lines[over.tooltip_line];
	canvas.area->set_tooltip_text(StateMachineRules::arrow_text(line.from_node, line.to_node));
}

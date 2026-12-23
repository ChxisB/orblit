/**************************************************************************/
/*  path_planar_editor_input.cpp                                          */

#include "core/input/input_event.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/planar/path_planar_editor_plugin.h"
#include "editor/scene/planar/path_planar_rules.h"
#include "editor/settings/editor_settings.h"
#include "scene/stage/viewport.h"

bool Path2DEditor::forward_gui_input(const Ref<InputEvent> &p_event) {
	if (!_can_edit_curve()) {
		return false;
	}
	const Ref<InputEventMouseButton> button = p_event;
	if (button.is_valid()) {
		return _on_button(button);
	}
	const Ref<InputEventMouseMotion> motion = p_event;
	return motion.is_valid() && _on_motion(motion);
}

// Snapping also records the guides to draw, so it runs only for events that
// use the position.
Path2DEditor::Pointer Path2DEditor::_snap_pointer(const Vector2 &p_screen) const {
	const Vector2 on_canvas = canvas_item_editor->get_canvas_transform().affine_inverse().xform(p_screen);
	const Vector2 snapped = canvas_item_editor->get_canvas_item_manipulator()->snap_point(on_canvas);

	Pointer pointer;
	pointer.to_screen = _curve_to_screen();
	pointer.screen = p_screen;
	pointer.curve = node->to_local(node->get_viewport()->get_popup_base_transform().affine_inverse().xform(snapped));
	pointer.grab_radius = GET_EDITOR_SETTING("editors/polygon_editor/point_grab_radius");
	return pointer;
}

bool Path2DEditor::_on_button(const Ref<InputEventMouseButton> &p_button) {
	const Pointer pointer = _snap_pointer(p_button->get_position());
	if (p_button->is_pressed()) {
		return _on_press(p_button, pointer);
	}
	if (p_button->get_button_index() != MouseButton::LEFT || action == ACTION_NONE) {
		return false;
	}
	_finish_drag(pointer);
	return true;
}

bool Path2DEditor::_on_press(const Ref<InputEventMouseButton> &p_button, const Pointer &p_pointer) {
	if (action == ACTION_NONE) {
		original_mouse_pos = p_pointer.screen;
		if (_press_on_point(p_button, p_pointer)) {
			return true;
		}
	}
	const MouseButton index = p_button->get_button_index();
	if (index == MouseButton::RIGHT && action != ACTION_NONE) {
		_cancel_current_action();
		return true;
	}
	if (index != MouseButton::LEFT) {
		return false;
	}
	if (mode == MODE_CREATE || (mode == MODE_EDIT && p_button->is_command_or_control_pressed())) {
		_add_point(p_pointer);
		return true;
	}
	if (mode == MODE_EDIT && on_edge) {
		_split_segment(p_pointer);
		return true;
	}
	return false;
}

// Points are tried in order, so the earliest of a stack of them is taken.
bool Path2DEditor::_press_on_point(const Ref<InputEventMouseButton> &p_button, const Pointer &p_pointer) {
	const MouseButton index = p_button->get_button_index();
	const bool right_deletes = index == MouseButton::RIGHT && (mode == MODE_EDIT || mode == MODE_CREATE);
	const bool deletes = right_deletes || (index == MouseButton::LEFT && mode == MODE_DELETE);

	for (int i = 0; i < node->get_curve()->get_point_count(); i++) {
		if (index == MouseButton::LEFT && _start_drag_at(i, p_pointer, p_button->is_shift_pressed())) {
			return true;
		}
		if (deletes && _delete_at(i, p_pointer)) {
			return true;
		}
	}
	return false;
}

bool Path2DEditor::_start_drag_at(int p_index, const Pointer &p_pointer, bool p_shift) {
	if (mode != MODE_EDIT && mode != MODE_EDIT_CURVE) {
		return false;
	}
	const Ref<Curve2D> curve = node->get_curve();
	const Vector2 position = curve->get_point_position(p_index);
	// Points only move in the point tool. Shift reaches the handles under them.
	if (mode == MODE_EDIT && !p_shift && p_pointer.touches(position)) {
		action = ACTION_MOVING_POINT;
		action_point = p_index;
		moving_from = position;
		moving_screen_from = p_pointer.screen;
		return true;
	}

	control_points_in_range = 0;
	if (p_index < curve->get_point_count() - 1 && p_pointer.touches(position + curve->get_point_out(p_index))) {
		_take_handle(p_index, ACTION_MOVING_OUT);
		control_points_in_range++;
	}
	if (p_index > 0 && p_pointer.touches(position + curve->get_point_in(p_index))) {
		_take_handle(p_index, ACTION_MOVING_IN);
		control_points_in_range++;
	}
	if (control_points_in_range == 0) {
		return false;
	}
	moving_screen_from = p_pointer.screen;
	return true;
}

// Both handles are remembered, so that cancel and undo can put back a pair that
// was not mirrored to begin with.
void Path2DEditor::_take_handle(int p_index, Action p_side) {
	const Ref<Curve2D> curve = node->get_curve();
	const bool takes_in = p_side == ACTION_MOVING_IN;
	action = p_side;
	action_point = p_index;
	moving_from = takes_in ? curve->get_point_in(p_index) : curve->get_point_out(p_index);
	opposite_from = takes_in ? curve->get_point_out(p_index) : curve->get_point_in(p_index);
}

bool Path2DEditor::_delete_at(int p_index, const Pointer &p_pointer) {
	const Ref<Curve2D> curve = node->get_curve();
	const Vector2 position = curve->get_point_position(p_index);
	if (p_pointer.touches(position)) {
		_remove_point(p_index);
		return true;
	}
	if (p_pointer.touches(position + curve->get_point_out(p_index))) {
		_remove_handle(p_index, ACTION_MOVING_OUT);
		return true;
	}
	if (p_pointer.touches(position + curve->get_point_in(p_index))) {
		_remove_handle(p_index, ACTION_MOVING_IN);
		return true;
	}
	return false;
}

void Path2DEditor::_remove_point(int p_index) {
	const Ref<Curve2D> curve = node->get_curve();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Remove Point from Curve"));
	undo_redo->add_do_method(curve.ptr(), "remove_point", p_index);
	undo_redo->add_undo_method(curve.ptr(), "add_point", curve->get_point_position(p_index), curve->get_point_in(p_index), curve->get_point_out(p_index), p_index);
	_commit_with_refresh(true);
}

void Path2DEditor::_remove_handle(int p_index, Action p_side) {
	const Ref<Curve2D> curve = node->get_curve();
	const bool takes_in = p_side == ACTION_MOVING_IN;
	const StringName setter = takes_in ? "set_point_in" : "set_point_out";

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(takes_in ? TTR("Remove In-Control from Curve") : TTR("Remove Out-Control from Curve"));
	undo_redo->add_do_method(curve.ptr(), setter, p_index, Vector2());
	undo_redo->add_undo_method(curve.ptr(), setter, p_index, takes_in ? curve->get_point_in(p_index) : curve->get_point_out(p_index));
	_commit_with_refresh(true);
}

// The new point follows the mouse until the button comes up.
void Path2DEditor::_drag_new_point(int p_index, Action p_action, const Vector2 &p_screen) {
	action = p_action;
	action_point = p_index;
	moving_from = node->get_curve()->get_point_position(p_index);
	moving_screen_from = p_screen;
	canvas_item_editor->update_viewport();
}

void Path2DEditor::_add_point(const Pointer &p_pointer) {
	const Ref<Curve2D> curve = node->get_curve();
	curve->add_point(p_pointer.curve);
	_drag_new_point(curve->get_point_count() - 1, ACTION_MOVING_NEW_POINT, p_pointer.screen);
}

void Path2DEditor::_split_segment(const Pointer &p_pointer) {
	const Ref<Curve2D> curve = node->get_curve();
	// Unsnapped, so the new point starts on the curve that was clicked.
	const Vector2 at = p_pointer.to_screen.affine_inverse().xform(p_pointer.screen);
	const int index = path_planar_rules::segment_at_offset(curve, curve->get_closest_offset(at)) + 1;
	curve->add_point(at, Vector2(), Vector2(), index);
	on_edge = false;
	_drag_new_point(index, ACTION_MOVING_NEW_POINT_FROM_SPLIT, p_pointer.screen);
}

bool Path2DEditor::_on_motion(const Ref<InputEventMouseMotion> &p_motion) {
	if (control_points_in_range == 2) {
		_pick_overlapping_handle(p_motion->get_relative());
	}
	if (action == ACTION_NONE && mode == MODE_EDIT && _follow_edge(p_motion->get_position())) {
		return true;
	}
	if (action == ACTION_NONE) {
		return false;
	}
	_drag_to(_snap_pointer(p_motion->get_position()));
	canvas_item_editor->update_viewport();
	return true;
}

// Takes the handle that the drag pulls outwards.
void Path2DEditor::_pick_overlapping_handle(const Vector2 &p_relative) {
	control_points_in_range = 0;
	const Ref<Curve2D> curve = node->get_curve();
	const Vector2 drag = _curve_to_screen().affine_inverse().basis_xform(p_relative);
	const Vector2 here = curve->get_point_position(action_point);
	const Vector2 to_previous = curve->get_point_position(action_point - 1) - here;
	const Vector2 to_next = curve->get_point_position(action_point + 1) - here;
	const bool takes_in = path_planar_rules::leans_toward(drag, to_previous, to_next);
	_take_handle(action_point, takes_in ? ACTION_MOVING_IN : ACTION_MOVING_OUT);
}

// Shows where a click would split the curve. Returns whether the motion is
// used up by that.
bool Path2DEditor::_follow_edge(const Vector2 &p_screen) {
	const Ref<Curve2D> curve = node->get_curve();
	if (curve->get_point_count() < 2) {
		return true;
	}
	const bool was_on_edge = on_edge;
	const Transform2D to_screen = _curve_to_screen();
	const real_t radius = GET_EDITOR_SETTING("editors/polygon_editor/point_grab_radius");

	edge_point = to_screen.xform(curve->get_closest_point(to_screen.affine_inverse().xform(p_screen)));
	// A point or a handle in reach is grabbed rather than split.
	on_edge = edge_point.distance_to(p_screen) <= radius && !path_planar_rules::is_near_handle(curve, to_screen, p_screen, radius);

	if (!on_edge && !was_on_edge) {
		return false;
	}
	canvas_item_editor->update_viewport();
	return true;
}

Vector2 Path2DEditor::_dragged_value(const Pointer &p_pointer) const {
	return moving_from + p_pointer.to_screen.affine_inverse().basis_xform(p_pointer.screen - moving_screen_from);
}

Vector2 Path2DEditor::_mirrored(const Vector2 &p_handle) const {
	return path_planar_rules::mirrored_handle(p_handle, mirror_handle_length, opposite_from.length());
}

void Path2DEditor::_drag_to(const Pointer &p_pointer) {
	const Ref<Curve2D> curve = node->get_curve();
	switch (action) {
		case ACTION_NONE: {
		} break;
		case ACTION_MOVING_POINT:
		case ACTION_MOVING_NEW_POINT:
		case ACTION_MOVING_NEW_POINT_FROM_SPLIT: {
			curve->set_point_position(action_point, p_pointer.curve);
		} break;
		case ACTION_MOVING_IN: {
			const Vector2 value = _dragged_value(p_pointer);
			curve->set_point_in(action_point, value);
			if (mirror_handle_angle) {
				curve->set_point_out(action_point, _mirrored(value));
			}
		} break;
		case ACTION_MOVING_OUT: {
			const Vector2 value = _dragged_value(p_pointer);
			curve->set_point_out(action_point, value);
			if (mirror_handle_angle) {
				curve->set_point_in(action_point, _mirrored(value));
			}
		} break;
	}
}

// The curve already shows the result, so the point actions are only recorded.
void Path2DEditor::_finish_drag(const Pointer &p_pointer) {
	const bool moved = original_mouse_pos != p_pointer.screen;
	switch (action) {
		case ACTION_NONE: {
		} break;
		case ACTION_MOVING_POINT: {
			if (moved) {
				_commit_point_move(p_pointer.curve);
			}
		} break;
		case ACTION_MOVING_NEW_POINT: {
			_commit_new_point(p_pointer.curve);
		} break;
		case ACTION_MOVING_NEW_POINT_FROM_SPLIT: {
			_commit_split(p_pointer.curve);
		} break;
		case ACTION_MOVING_IN:
		case ACTION_MOVING_OUT: {
			if (moved) {
				_commit_handle_move(_dragged_value(p_pointer));
			}
		} break;
	}
	action = ACTION_NONE;
	// A click on two stacked handles is over, so motion must not take one.
	control_points_in_range = 0;
}

void Path2DEditor::_commit_point_move(const Vector2 &p_to) {
	const Ref<Curve2D> curve = node->get_curve();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Move Point in Curve"));
	undo_redo->add_undo_method(curve.ptr(), "set_point_position", action_point, moving_from);
	undo_redo->add_do_method(curve.ptr(), "set_point_position", action_point, p_to);
	_commit_with_refresh(false);
}

void Path2DEditor::_commit_new_point(const Vector2 &p_at) {
	const Ref<Curve2D> curve = node->get_curve();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Add Point to Curve"));
	undo_redo->add_do_method(curve.ptr(), "add_point", p_at);
	undo_redo->add_do_method(curve.ptr(), "set_point_position", action_point, p_at);
	undo_redo->add_undo_method(curve.ptr(), "remove_point", curve->get_point_count() - 1);
	_commit_with_refresh(false);
}

void Path2DEditor::_commit_split(const Vector2 &p_at) {
	const Ref<Curve2D> curve = node->get_curve();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Split Curve"));
	undo_redo->add_do_method(curve.ptr(), "add_point", Vector2(), Vector2(), Vector2(), action_point);
	undo_redo->add_do_method(curve.ptr(), "set_point_position", action_point, p_at);
	undo_redo->add_undo_method(curve.ptr(), "remove_point", action_point);
	_commit_with_refresh(false);
}

void Path2DEditor::_commit_handle_move(const Vector2 &p_to) {
	const Ref<Curve2D> curve = node->get_curve();
	const bool takes_in = action == ACTION_MOVING_IN;
	const StringName dragged = takes_in ? "set_point_in" : "set_point_out";
	const StringName opposite = takes_in ? "set_point_out" : "set_point_in";

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(takes_in ? TTR("Move In-Control in Curve") : TTR("Move Out-Control in Curve"));
	undo_redo->add_do_method(curve.ptr(), dragged, action_point, p_to);
	undo_redo->add_undo_method(curve.ptr(), dragged, action_point, moving_from);
	if (mirror_handle_angle) {
		undo_redo->add_do_method(curve.ptr(), opposite, action_point, _mirrored(p_to));
		undo_redo->add_undo_method(curve.ptr(), opposite, action_point, opposite_from);
	}
	_commit_with_refresh(true);
}

void Path2DEditor::_cancel_current_action() {
	RETURN_IF_NULL(node);
	const Ref<Curve2D> curve = node->get_curve();
	RETURN_IF(curve.is_null());

	switch (action) {
		case ACTION_NONE: {
		} break;
		case ACTION_MOVING_POINT: {
			curve->set_point_position(action_point, moving_from);
		} break;
		case ACTION_MOVING_NEW_POINT: {
			curve->remove_point(curve->get_point_count() - 1);
		} break;
		case ACTION_MOVING_NEW_POINT_FROM_SPLIT: {
			curve->remove_point(action_point);
		} break;
		case ACTION_MOVING_IN: {
			curve->set_point_in(action_point, moving_from);
			curve->set_point_out(action_point, opposite_from);
		} break;
		case ACTION_MOVING_OUT: {
			curve->set_point_out(action_point, moving_from);
			curve->set_point_in(action_point, opposite_from);
		} break;
	}

	canvas_item_editor->update_viewport();
	action = ACTION_NONE;
	control_points_in_range = 0;
}

/**************************************************************************/
/*  runtime_entity_select_input.cpp                                       */

#ifdef DEBUG_ENABLED

#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/object/callable_mp.h"
#include "scene/debugger/runtime_entity_select.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/view_panner.h"

Point2 RuntimeEntitySelect::_to_game_position(const Point2 &in_window_pos) {
	return Stage::get_singleton()->get_root()->get_screen_transform().affine_inverse().xform(in_window_pos);
}

void RuntimeEntitySelect::_root_window_input(const Ref<InputEvent> &in_event) {
	const bool list_open = selection_list && selection_list->is_visible();
	if (node_select_type == NODE_TYPE_NONE || list_open) {
		// Platforms without subwindows never deliver input to the list themselves.
		if (list_open && selection_list->is_embedded()) {
			_forward_to_selection_list(in_event);
		}
		return;
	}

#ifdef TOOLS_ENABLED
	_queue_update_on_modifier_key(in_event);
#endif
	_update_cursor_shape();

	const Ref<InputEventMouseButton> button = in_event;
	const bool pressed = button.is_valid() && button->is_pressed();
	if (pressed) {
		list_shortcut_pressed = node_select_mode == SELECT_MODE_SINGLE && button->get_button_index() == MouseButton::RIGHT && button->is_alt_pressed();
	}

	if (camera_override) {
		if (_handle_camera_input(in_event)) {
			return;
		}
	} else if (pressed && _warn_pan_without_override(button)) {
		return;
	}

	if (selection_drag_state == SELECTION_DRAG_MOVE && _continue_box_drag(in_event)) {
		return;
	}
	if (button.is_valid()) {
		_track_mouse_button(button);
	}
	if (node_select_type == NODE_TYPE_2D) {
		_forward_to_manipulator(in_event);
	}
}

void RuntimeEntitySelect::_forward_to_selection_list(const Ref<InputEvent> &in_event) {
	Window *root = Stage::get_singleton()->get_root();
	root->set_disable_input_override(false);
	selection_list->push_input(in_event);
	member_callable(root->get_viewport(), &Viewport::set_disable_input_override).call_deferred(true);
}

#ifdef TOOLS_ENABLED
// The gizmo shown depends on the modifiers held, and a suspended game draws no
// frame that would show the change.
void RuntimeEntitySelect::_queue_update_on_modifier_key(const Ref<InputEvent> &in_event) {
	if (!Stage::get_singleton()->is_suspended() || !ci_manipulator->is_showing_transformation_gizmos()) {
		return;
	}

	const Ref<InputEventKey> key = in_event;
	if (key.is_valid() && !key->is_echo() && (key->get_keycode() == Key::CTRL || key->get_keycode() == Key::ALT || key->get_keycode() == Key::SHIFT)) {
		_queue_selection_update();
	}
}
#endif // TOOLS_ENABLED

// Returns whether the camera took the event.
bool RuntimeEntitySelect::_handle_camera_input(const Ref<InputEvent> &in_event) {
	if (node_select_type == NODE_TYPE_2D) {
		const bool used = panner->gui_input(in_event, Stage::get_singleton()->get_root()->get_visible_rect());
		if (is_panning != panner->is_panning()) {
			is_panning = panner->is_panning();
			_update_cursor_shape();
		}
		return used;
	}
#ifndef SPATIAL_DISABLED
	// A box drag or a list request belongs to selection, not to the camera.
	if (!list_shortcut_pressed && node_select_type == NODE_TYPE_3D && selection_drag_state == SELECTION_DRAG_NONE) {
		return _handle_3d_input(in_event);
	}
#endif // SPATIAL_DISABLED
	return false;
}

bool RuntimeEntitySelect::_is_pan_key_held() const {
	if (pan_shortcut.is_null()) {
		return false;
	}

	const InputEnabledScope input_enabled;
	const Input *input = Input::get_singleton();
	for (const Ref<InputEventKey> key : pan_shortcut->get_events()) {
		if (key.is_valid() && (input->is_key_pressed(key->get_keycode()) || input->is_physical_key_pressed(key->get_physical_keycode()))) {
			return true;
		}
	}
	return false;
}

// Panning does nothing without the camera override, so say why.
bool RuntimeEntitySelect::_warn_pan_without_override(const Ref<InputEventMouseButton> &in_button) {
	const MouseButton index = in_button->get_button_index();
	const bool attempted = index == MouseButton::MIDDLE || (index == MouseButton::LEFT && _is_pan_key_held());
	if (attempted) {
		_show_camera_override_message();
	}
	return attempted;
}

// Moves the far corner of the box to the pointer. A button event moves it too,
// as wheel zoom changes what is under the pointer, and is still handled after.
bool RuntimeEntitySelect::_continue_box_drag(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseMotion> motion = in_event;
	const Ref<InputEventMouseButton> button = in_event;
	if (motion.is_valid() || button.is_valid()) {
		const Ref<InputEventMouse> mouse = in_event;
		_update_selection_drag(_to_game_position(mouse->get_position()));
	}
	return motion.is_valid();
}

void RuntimeEntitySelect::_track_mouse_button(const Ref<InputEventMouseButton> &in_button) {
	const MouseButton index = in_button->get_button_index();
	const bool is_3d = node_select_type == NODE_TYPE_3D;
	if (is_3d && selection_drag_state == SELECTION_DRAG_MOVE && !in_button->is_pressed() && index == MouseButton::LEFT) {
		_release_3d_box_drag(in_button->get_position());
	}
	if (!in_button->is_pressed()) {
		return;
	}

	if (index != MouseButton::NONE) {
		multi_shortcut_pressed = in_button->is_shift_pressed();
	}
	if (is_3d && (list_shortcut_pressed || index == MouseButton::LEFT)) {
		selection_position = _to_game_position(in_button->get_position());
	}
}

// Hands the box to the next physics frame, which can query the world.
void RuntimeEntitySelect::_release_3d_box_drag(const Point2 &in_window_pos) {
	selection_drag_state = SELECTION_DRAG_END;
	selection_drag_area = selection_drag_area.abs();
	_update_selection_drag();

	// A box too small to select with is a click where the button came up.
	if (multi_shortcut_pressed) {
		selection_position = _to_game_position(in_window_pos);
	}
}

void RuntimeEntitySelect::_forward_to_manipulator(const Ref<InputEvent> &in_event) {
	const InputEnabledScope input_enabled;
	const Ref<InputEventMouse> mouse = in_event;
	if (mouse.is_valid()) {
		// An embedded game window offsets the pointer.
		mouse->set_position(Stage::get_singleton()->get_root()->get_popup_base_transform().xform(mouse->get_position()));
	}
	if (ci_manipulator->gui_input(in_event)) {
		return;
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (!camera_override && ci_manipulator->get_tool() == CanvasItemManipulator::TOOL_PAN && button.is_valid() && button->is_pressed()) {
		_show_camera_override_message();
	}
}

#endif // DEBUG_ENABLED

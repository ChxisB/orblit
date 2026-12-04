/**************************************************************************/
/*  view_spatial_controller_input.cpp                                     */

#if defined(DEBUG_ENABLED) && !defined(SPATIAL_DISABLED)

#include "core/input/input.h"
#include "core/input/shortcut.h"
#include "scene/debugger/debugger_helpers.h"
#include "scene/debugger/view_spatial_controller.h"
#include "scene/stage/stage.h"

using namespace View3DControllerConsts;

View3DController::ModifierChoice View3DController::_read_modifier_choice(NavigationMode in_mode, NavigationMouseButton in_button, ShortcutName in_first, ShortcutName in_second) {
	ModifierChoice choice;
	choice.mode = in_mode;
	choice.button = in_button;
	// A modifier with no key counts as held, so one key bindings still work.
	choice.held = DebuggerHelpers::is_shortcut_pressed(in_first, inputs, true) && DebuggerHelpers::is_shortcut_pressed(in_second, inputs, true);

	const ShortcutName names[2] = { in_first, in_second };
	for (const ShortcutName name : names) {
		// Indexing adds an empty entry, so a missing modifier is reported once.
		const Ref<Shortcut> &shortcut = inputs[name];
		if (shortcut.is_valid()) {
			choice.key_count += shortcut->get_events().size();
		}
	}
	choice.bound = !DebuggerHelpers::is_shortcut_empty(in_first, inputs) || !DebuggerHelpers::is_shortcut_empty(in_second, inputs);
	return choice;
}

Vector<View3DController::ModifierChoice> View3DController::_read_modifier_choices() {
	Vector<ModifierChoice> choices;
	// A captured mouse is free looking, where modifiers pick nothing.
	if (Input::get_singleton()->get_mouse_mode() == Input::MouseMode::MOUSE_MODE_CAPTURED) {
		return choices;
	}
	choices.push_back(_read_modifier_choice(NAV_MODE_ORBIT, orbit_mouse_button, SHORTCUT_ORBIT_MOD_1, SHORTCUT_ORBIT_MOD_2));
	choices.push_back(_read_modifier_choice(NAV_MODE_PAN, pan_mouse_button, SHORTCUT_PAN_MOD_1, SHORTCUT_PAN_MOD_2));
	choices.push_back(_read_modifier_choice(NAV_MODE_ZOOM, zoom_mouse_button, SHORTCUT_ZOOM_MOD_1, SHORTCUT_ZOOM_MOD_2));
	choices.sort();
	return choices;
}

// The gesture bound to this mouse button whose modifiers are held.
View3DController::NavigationMode View3DController::_find_button_mode(const Vector<ModifierChoice> &in_choices, NavigationMouseButton in_button) {
	for (const ModifierChoice &choice : in_choices) {
		if (choice.button == in_button && choice.held) {
			return choice.mode;
		}
	}
	return NAV_MODE_NONE;
}

// The right button also serves freelook, and pans an orthogonal view.
View3DController::NavigationMode View3DController::_get_look_drag_mode(bool in_right_held, const Vector<ModifierChoice> &in_choices) const {
	const NavigationMode chosen = _find_button_mode(in_choices, NAV_MOUSE_BUTTON_RIGHT);
	if (in_right_held && chosen != NAV_MODE_NONE) {
		return chosen;
	}
	if (flight.active) {
		return NAV_MODE_LOOK;
	}
	return orthogonal ? NAV_MODE_PAN : NAV_MODE_NONE;
}

View3DController::NavigationMode View3DController::_get_drag_mode(BitField<MouseButtonMask> in_buttons, const Vector<ModifierChoice> &in_choices) const {
	if (in_buttons.has_flag(MouseButtonMask::LEFT)) {
		return _find_button_mode(in_choices, NAV_MOUSE_BUTTON_LEFT);
	}
	const bool right_held = in_buttons.has_flag(MouseButtonMask::RIGHT);
	if (flight.active || right_held) {
		return _get_look_drag_mode(right_held, in_choices);
	}

	// In order of precedence when several are held.
	const MouseButtonMask masks[3] = { MouseButtonMask::MIDDLE, MouseButtonMask::MB_XBUTTON1, MouseButtonMask::MB_XBUTTON2 };
	const NavigationMouseButton buttons[3] = { NAV_MOUSE_BUTTON_MIDDLE, NAV_MOUSE_BUTTON_4, NAV_MOUSE_BUTTON_5 };
	for (int i = 0; i < 3; i++) {
		if (in_buttons.has_flag(masks[i])) {
			return _find_button_mode(in_choices, buttons[i]);
		}
	}

	if (!emulate_3_button_mouse) {
		return NAV_MODE_NONE;
	}
	// A trackpad has no buttons to choose with, so only real keys count.
	for (const ModifierChoice &choice : in_choices) {
		if (choice.held && choice.bound) {
			return choice.mode;
		}
	}
	return NAV_MODE_NONE;
}

void View3DController::_zoom_step(real_t in_speed_scale, real_t in_distance_scale) {
	if (flight.active) {
		scale_freelook_speed(in_speed_scale);
	} else {
		scale_cursor_distance(in_distance_scale);
	}
}

void View3DController::cancel_navigation() {
	navigating = false;
	navigation_cancelled = true;
	cursor = previous_cursor;
}

bool View3DController::_handle_mouse_button(const Ref<InputEventMouseButton> &in_button) {
	if (in_button->get_button_index() == MouseButton::RIGHT && in_button->is_pressed() && navigating) {
		cancel_navigation();
		return true;
	}
	if (in_button->is_released() && navigating) {
		navigating = false;
	}

	const real_t step = 1 + (ZOOM_FREELOOK_MULTIPLIER - 1) * in_button->get_factor();
	switch (in_button->get_button_index()) {
		case MouseButton::WHEEL_UP:
			_zoom_step(step, 1.0 / step);
			return true;
		case MouseButton::WHEEL_DOWN:
			_zoom_step(1.0 / step, step);
			return true;
		default:
			return false;
	}
}

bool View3DController::_handle_mouse_motion(const Ref<InputEventMouseMotion> &in_motion, const Rect2 &in_surface_rect, const Vector<ModifierChoice> &in_choices) {
	// After a cancel, the drag stays dead until every button is up.
	if (in_motion->get_button_mask() == MouseButtonMask::NONE) {
		navigation_cancelled = false;
	}
	if (navigation_cancelled) {
		return false;
	}
	if (!navigating) {
		previous_cursor = cursor;
	}

	switch (_get_drag_mode(in_motion->get_button_mask(), in_choices)) {
		case NAV_MODE_PAN:
			cursor_pan(in_motion, get_warped_mouse_motion(in_motion, in_surface_rect));
			break;
		case NAV_MODE_ZOOM:
			cursor_zoom(in_motion, in_motion->get_relative());
			break;
		case NAV_MODE_ORBIT:
			cursor_orbit(in_motion, get_warped_mouse_motion(in_motion, in_surface_rect));
			break;
		case NAV_MODE_LOOK:
			cursor_look(in_motion, get_warped_mouse_motion(in_motion, in_surface_rect));
			break;
		default:
			return false;
	}

	if (!flight.active) {
		navigating = true;
	}
	return true;
}

bool View3DController::_handle_pan_gesture(const Ref<InputEventPanGesture> &in_gesture, const Vector<ModifierChoice> &in_choices) {
	// A gesture has no button, so the first held modifiers decide.
	NavigationMode mode = NAV_MODE_NONE;
	for (const ModifierChoice &choice : in_choices) {
		if (choice.held) {
			mode = choice.mode;
			break;
		}
	}

	const Vector2 delta = in_gesture->get_delta();
	switch (mode) {
		case NAV_MODE_PAN:
			cursor_pan(in_gesture, -delta);
			return true;
		case NAV_MODE_ZOOM:
			cursor_zoom(in_gesture, delta);
			return true;
		case NAV_MODE_ORBIT:
			cursor_orbit(in_gesture, -delta);
			return true;
		case NAV_MODE_LOOK:
			cursor_look(in_gesture, delta);
			return true;
		default:
			return false;
	}
}

bool View3DController::_handle_fov_shortcuts() {
	bool pressed = false;
	const float old_fov_scale = cursor.fov_scale;

	if (DebuggerHelpers::is_shortcut_pressed(SHORTCUT_FOV_DECREASE, inputs)) {
		cursor.fov_scale = CLAMP(cursor.fov_scale - 0.05, CAMERA_MIN_FOV_SCALE, CAMERA_MAX_FOV_SCALE);
		pressed = true;
	}
	if (DebuggerHelpers::is_shortcut_pressed(SHORTCUT_FOV_INCREASE, inputs)) {
		cursor.fov_scale = CLAMP(cursor.fov_scale + 0.05, CAMERA_MIN_FOV_SCALE, CAMERA_MAX_FOV_SCALE);
		pressed = true;
	}
	if (DebuggerHelpers::is_shortcut_pressed(SHORTCUT_FOV_RESET, inputs)) {
		cursor.fov_scale = 1;
		pressed = true;
	}

	if (old_fov_scale != cursor.fov_scale) {
		emit_signal(CACHED_NAME("fov_scaled"));
	}
	return pressed;
}

bool View3DController::gui_input(const Ref<InputEvent> &in_event, const Rect2 &in_surface_rect) {
	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		return _handle_mouse_button(button);
	}

	const Vector<ModifierChoice> choices = _read_modifier_choices();

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		return _handle_mouse_motion(motion, in_surface_rect, choices);
	}
	const Ref<InputEventMagnifyGesture> magnify = in_event;
	if (magnify.is_valid()) {
		_zoom_step(magnify->get_factor(), 1.0 / magnify->get_factor());
		return true;
	}
	const Ref<InputEventPanGesture> pan = in_event;
	if (pan.is_valid()) {
		return _handle_pan_gesture(pan, choices);
	}
	const Ref<InputEventKey> key = in_event;
	if (key.is_valid() && key->is_pressed() && !key->is_echo() && key->get_keycode() == Key::ESCAPE && navigating) {
		cancel_navigation();
		return true;
	}
	// Any other event is a chance to notice a held field of view key.
	return _handle_fov_shortcuts();
}

#endif // DEBUG_ENABLED && !SPATIAL_DISABLED

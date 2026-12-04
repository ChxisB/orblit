/**************************************************************************/
/*  view_panner.cpp                                                       */

#include "view_panner.h"

#include "core/input/input.h"
#include "core/input/shortcut.h"
#include "core/os/keyboard.h"
#include "scene/stage/viewport.h"

bool ViewPanner::gui_input(const Ref<InputEvent> &in_event, Rect2 in_canvas_rect) {
	Ref<InputEventMouseButton> mb = in_event;
	if (mb.is_valid()) {
		Vector2 scroll_vec = Vector2((mb->get_button_index() == MouseButton::WHEEL_RIGHT) - (mb->get_button_index() == MouseButton::WHEEL_LEFT), (mb->get_button_index() == MouseButton::WHEEL_DOWN) - (mb->get_button_index() == MouseButton::WHEEL_UP));
		// Moving the scroll wheel sends two events: one with pressed as true,
		// and one with pressed as false. Make sure we only process one of them.
		if (scroll_vec != Vector2() && mb->is_pressed()) {
			if (control_scheme == SCROLL_PANS) {
				if (mb->is_ctrl_pressed()) {
					if (scroll_vec.y != 0) {
						// Compute the zoom factor.
						float zoom_factor = mb->get_factor() <= 0 ? 1.0 : mb->get_factor();
						zoom_factor = ((scroll_zoom_factor - 1.0) * zoom_factor) + 1.0;
						float zoom = scroll_vec.y > 0 ? 1.0 / scroll_zoom_factor : scroll_zoom_factor;
						zoom_callback.call(zoom, mb->get_position(), in_event);
						return true;
					}
				} else {
					Vector2 panning = scroll_vec * mb->get_factor();
					if (pan_axis == PAN_AXIS_HORIZONTAL) {
						panning = Vector2(panning.x + panning.y, 0);
					} else if (pan_axis == PAN_AXIS_VERTICAL) {
						panning = Vector2(0, panning.x + panning.y);
					} else if (mb->is_shift_pressed()) {
						panning = Vector2(panning.y, panning.x);
					}
					pan_callback.call(-panning * scroll_speed, in_event);
					return true;
				}
			} else {
				if (mb->is_ctrl_pressed()) {
					Vector2 panning = scroll_vec * mb->get_factor();
					if (pan_axis == PAN_AXIS_HORIZONTAL) {
						panning = Vector2(panning.x + panning.y, 0);
					} else if (pan_axis == PAN_AXIS_VERTICAL) {
						panning = Vector2(0, panning.x + panning.y);
					} else if (mb->is_shift_pressed()) {
						panning = Vector2(panning.y, panning.x);
					}
					pan_callback.call(-panning * scroll_speed, in_event);
					return true;
				} else if (!mb->is_shift_pressed() && scroll_vec.y != 0) {
					// Compute the zoom factor.
					float zoom_factor = mb->get_factor() <= 0 ? 1.0 : mb->get_factor();
					zoom_factor = ((scroll_zoom_factor - 1.0) * zoom_factor) + 1.0;
					float zoom = scroll_vec.y > 0 ? 1.0 / scroll_zoom_factor : scroll_zoom_factor;
					zoom_callback.call(zoom, mb->get_position(), in_event);
					return true;
				}
			}
		}

		// Alt is not used for button presses, so ignore it.
		if (mb->is_alt_pressed()) {
			return false;
		}

		drag_type = DragType::DRAG_TYPE_NONE;

		bool is_drag_zoom_event = mb->get_button_index() == MouseButton::MIDDLE && mb->is_ctrl_pressed();

		if (is_drag_zoom_event) {
			if (mb->is_pressed()) {
				drag_type = DragType::DRAG_TYPE_ZOOM;
				drag_zoom_position = mb->get_position();
			}
			return true;
		}

		bool is_drag_pan_event = mb->get_button_index() == MouseButton::MIDDLE ||
				(enable_rmb && mb->get_button_index() == MouseButton::RIGHT) ||
				(!simple_panning_enabled && mb->get_button_index() == MouseButton::LEFT && is_panning()) ||
				(force_drag && mb->get_button_index() == MouseButton::LEFT);

		if (is_drag_pan_event) {
			if (mb->is_pressed()) {
				drag_type = DragType::DRAG_TYPE_PAN;
			}
			return mb->get_button_index() != MouseButton::LEFT || mb->is_pressed(); // Don't consume LMB release events (it fixes some selection problems).
		}
	}

	Ref<InputEventMouseMotion> mm = in_event;
	if (mm.is_valid()) {
		if (drag_type == DragType::DRAG_TYPE_PAN) {
			Viewport *warped_panning_viewport = (warped_panning_owner ? warped_panning_owner->get_viewport() : nullptr);
			if (warped_panning_viewport && in_canvas_rect.has_area()) {
				pan_callback.call(warped_panning_viewport->wrap_mouse_in_rect(mm->get_relative(), in_canvas_rect), in_event);
			} else {
				pan_callback.call(mm->get_relative(), in_event);
			}
			return true;
		} else if (drag_type == DragType::DRAG_TYPE_ZOOM) {
			float drag_zoom_distance = 0.0;
			if (zoom_style == ZoomStyle::ZOOM_VERTICAL) {
				drag_zoom_distance = mm->get_relative().y;
			} else if (zoom_style == ZoomStyle::ZOOM_HORIZONTAL) {
				drag_zoom_distance = mm->get_relative().x * -1.0; // Needs to be flipped to match the 3D horizontal zoom style.
			}
			float drag_zoom_factor = 1.0 + (drag_zoom_distance * scroll_zoom_factor * drag_zoom_sensitivity_factor);
			zoom_callback.call(drag_zoom_factor, drag_zoom_position, in_event);
			return true;
		}
	}

	Ref<InputEventMagnifyGesture> magnify_gesture = in_event;
	if (magnify_gesture.is_valid()) {
		// Zoom gesture
		zoom_callback.call(magnify_gesture->get_factor(), magnify_gesture->get_position(), in_event);
		return true;
	}

	Ref<InputEventPanGesture> pan_gesture = in_event;
	if (pan_gesture.is_valid()) {
		if (pan_gesture->is_ctrl_pressed()) {
			// Zoom gesture.
			float pan_zoom_factor = 1.02f;
			float zoom_direction = pan_gesture->get_delta().x - pan_gesture->get_delta().y;
			if (zoom_direction == 0.f) {
				return true;
			}
			float zoom = zoom_direction < 0 ? 1.0 / pan_zoom_factor : pan_zoom_factor;
			zoom_callback.call(zoom, pan_gesture->get_position(), in_event);
			return true;
		}
		pan_callback.call(-pan_gesture->get_delta(), in_event);
	}

	Ref<InputEventScreenDrag> screen_drag = in_event;
	if (screen_drag.is_valid()) {
		if (Input::get_singleton()->is_emulating_mouse_from_touch() || Input::get_singleton()->is_emulating_touch_from_mouse()) {
			// This set of events also generates/is generated by
			// InputEventMouseButton/InputEventMouseMotion events which will be processed instead.
		} else {
			pan_callback.call(screen_drag->get_relative(), in_event);
		}
	}

	Ref<InputEventKey> k = in_event;
	if (k.is_valid()) {
		if (pan_view_shortcut.is_valid() && pan_view_shortcut->matches_event(k)) {
			pan_key_pressed = k->is_pressed();
			if (simple_panning_enabled || Input::get_singleton()->get_mouse_button_mask().has_flag(MouseButtonMask::LEFT)) {
				if (pan_key_pressed) {
					drag_type = DragType::DRAG_TYPE_PAN;
				} else if (drag_type == DragType::DRAG_TYPE_PAN) {
					drag_type = DragType::DRAG_TYPE_NONE;
				}
			}
			return true;
		}
	}

	return false;
}

void ViewPanner::release_pan_key() {
	pan_key_pressed = false;
	if (drag_type == DragType::DRAG_TYPE_PAN) {
		drag_type = DragType::DRAG_TYPE_NONE;
	}
}

void ViewPanner::set_callbacks(Callable in_pan_callback, Callable in_zoom_callback) {
	pan_callback = in_pan_callback;
	zoom_callback = in_zoom_callback;
}

void ViewPanner::set_control_scheme(ControlScheme in_scheme) {
	control_scheme = in_scheme;
}

void ViewPanner::set_enable_rmb(bool in_enable) {
	enable_rmb = in_enable;
}

void ViewPanner::set_pan_shortcut(Ref<Shortcut> in_shortcut) {
	pan_view_shortcut = in_shortcut;
	pan_key_pressed = false;
}

void ViewPanner::set_simple_panning_enabled(bool in_enabled) {
	simple_panning_enabled = in_enabled;
}

void ViewPanner::set_scroll_speed(int in_scroll_speed) {
	RETURN_IF(in_scroll_speed <= 0);
	scroll_speed = in_scroll_speed;
}

void ViewPanner::set_scroll_zoom_factor(float in_scroll_zoom_factor) {
	RETURN_IF(in_scroll_zoom_factor <= 1.0);
	scroll_zoom_factor = in_scroll_zoom_factor;
}

void ViewPanner::set_pan_axis(PanAxis in_pan_axis) {
	pan_axis = in_pan_axis;
}

void ViewPanner::set_zoom_style(ZoomStyle in_zoom_style) {
	zoom_style = in_zoom_style;
}

void ViewPanner::setup(ControlScheme in_scheme, Ref<Shortcut> in_shortcut, bool in_simple_panning) {
	set_control_scheme(in_scheme);
	set_pan_shortcut(in_shortcut);
	set_simple_panning_enabled(in_simple_panning);
}

void ViewPanner::setup_warped_panning(Entity *in_owner, bool in_allowed) {
	warped_panning_owner = in_allowed ? in_owner : nullptr;
}

bool ViewPanner::is_panning() const {
	return (drag_type == DragType::DRAG_TYPE_PAN) || pan_key_pressed;
}

void ViewPanner::set_force_drag(bool in_force) {
	force_drag = in_force;
}

ViewPanner::ViewPanner() {
	Array inputs = { InputEventKey::create_reference(Key::SPACE) };
	pan_view_shortcut.instantiate();
	pan_view_shortcut->set_events(inputs);
}

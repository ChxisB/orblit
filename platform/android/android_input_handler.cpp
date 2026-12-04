/**************************************************************************/
/*  android_input_handler.cpp                                             */

#include "android_input_handler.h"

#include "android_keys_utils.h"
#include "display_system_android.h"

#include "core/input/input.h"

void AndroidInputHandler::process_joy_event(AndroidInputHandler::JoypadEvent in_event) {
	switch (in_event.type) {
		case JOY_EVENT_BUTTON:
			Input::get_singleton()->joy_button(in_event.device, (JoyButton)in_event.index, in_event.pressed);
			break;
		case JOY_EVENT_AXIS:
			Input::get_singleton()->joy_axis(in_event.device, (JoyAxis)in_event.index, in_event.value);
			break;
		case JOY_EVENT_HAT:
			Input::get_singleton()->joy_hat(in_event.device, in_event.hat);
			break;
		default:
			return;
	}
}

void AndroidInputHandler::_set_key_modifier_state(Ref<InputEventWithModifiers> ev, Key in_keycode) {
	if (in_keycode != Key::SHIFT) {
		ev->set_shift_pressed(shift_mem);
	}
	if (in_keycode != Key::ALT) {
		ev->set_alt_pressed(alt_mem);
	}
	if (in_keycode != Key::META) {
		ev->set_meta_pressed(meta_mem);
	}
	if (in_keycode != Key::CTRL) {
		ev->set_ctrl_pressed(control_mem);
	}
}

void AndroidInputHandler::process_key_event(int in_physical_keycode, int in_unicode, int in_key_label, bool in_pressed, bool in_echo) {
	static char32_t prev_wc = 0;
	char32_t unicode = in_unicode;
	if ((in_unicode & 0xfffffc00) == 0xd800) {
		if (prev_wc != 0) {
			PRINT_ERROR("invalid utf16 surrogate input");
		}
		prev_wc = unicode;
		return; // Skip surrogate.
	} else if ((unicode & 0xfffffc00) == 0xdc00) {
		if (prev_wc == 0) {
			PRINT_ERROR("invalid utf16 surrogate input");
			return; // Skip invalid surrogate.
		}
		unicode = (prev_wc << 10UL) + unicode - ((0xd800 << 10UL) + 0xdc00 - 0x10000);
		prev_wc = 0;
	} else {
		prev_wc = 0;
	}

	Ref<InputEventKey> ev;
	ev.instantiate();

	Key physical_keycode = orblit_code_from_android_code(in_physical_keycode);
	Key keycode;
	if (unicode == '\b') { // 0x08
		keycode = Key::BACKSPACE;
	} else if (unicode == '\t') { // 0x09
		keycode = Key::TAB;
	} else if (unicode == '\n') { // 0x0A
		keycode = Key::ENTER;
	} else if (unicode == 0x1B) {
		keycode = Key::ESCAPE;
	} else if (unicode == 0x1F) {
		keycode = Key::KEY_DELETE;
	} else {
		keycode = fix_keycode(unicode, physical_keycode);
	}

	switch (physical_keycode) {
		case Key::SHIFT: {
			shift_mem = in_pressed;
		} break;
		case Key::ALT: {
			alt_mem = in_pressed;
		} break;
		case Key::CTRL: {
			control_mem = in_pressed;
		} break;
		case Key::META: {
			meta_mem = in_pressed;
		} break;
		default:
			break;
	}

	ev->set_keycode(keycode);
	ev->set_physical_keycode(physical_keycode);
	ev->set_key_label(fix_key_label(in_key_label, keycode));
	ev->set_unicode(fix_unicode(unicode));
	ev->set_location(orblit_location_from_android_code(in_physical_keycode));
	ev->set_pressed(in_pressed);
	ev->set_echo(in_echo);

	_set_key_modifier_state(ev, keycode);

	if (in_physical_keycode == AKEYCODE_BACK && in_pressed) {
		if (DisplaySystemAndroid *dsa = Object::cast_to<DisplaySystemAndroid>(DisplaySystem::get_singleton())) {
			dsa->send_window_event(DisplaySystemEnums::WINDOW_EVENT_GO_BACK_REQUEST, true);
		}
	}

	Input::get_singleton()->parse_input_event(ev);
}

void AndroidInputHandler::_cancel_all_touch() {
	_parse_all_touch(false, true);
	touch.clear();
}

void AndroidInputHandler::_parse_all_touch(bool in_pressed, bool in_canceled) {
	if (touch.size()) {
		//end all if exist
		for (int i = 0; i < touch.size(); i++) {
			Ref<InputEventScreenTouch> ev;
			ev.instantiate();
			ev->set_index(touch[i].id);
			ev->set_pressed(in_pressed);
			ev->set_canceled(in_canceled);
			ev->set_position(touch[i].pos);
			ev->set_double_tap(touch[i].double_tap);
			ev->set_long_press(touch[i].long_press);
			Input::get_singleton()->parse_input_event(ev);
		}
	}
}

void AndroidInputHandler::_release_all_touch() {
	_parse_all_touch(false, false);
	touch.clear();
}

void AndroidInputHandler::process_touch_event(int in_event, int in_pointer, const Vector<TouchPos> &in_points_arg) {
	switch (in_event) {
		case AMOTION_EVENT_ACTION_DOWN: { //gesture begin
			// Release any remaining touches or mouse event
			_release_mouse_event_info();
			_release_all_touch();

			touch.resize(in_points_arg.size());
			for (int i = 0; i < in_points_arg.size(); i++) {
				touch.write[i].id = in_points_arg[i].id;
				touch.write[i].pos = in_points_arg[i].pos;
				touch.write[i].pressure = in_points_arg[i].pressure;
				touch.write[i].tilt = in_points_arg[i].tilt;
				touch.write[i].double_tap = in_points_arg[i].double_tap;
				touch.write[i].long_press = in_points_arg[i].long_press;
			}

			//send touch
			_parse_all_touch(true, false);

		} break;
		case AMOTION_EVENT_ACTION_MOVE: { //motion
			if (touch.size() != in_points_arg.size()) {
				return;
			}

			for (int i = 0; i < touch.size(); i++) {
				int idx = -1;
				for (int j = 0; j < in_points_arg.size(); j++) {
					if (touch[i].id == in_points_arg[j].id) {
						idx = j;
						break;
					}
				}

				CONTINUE_IF(idx == -1);

				if (touch[i].pos == in_points_arg[idx].pos) {
					continue; // Don't move unnecessarily.
				}

				Ref<InputEventScreenDrag> ev;
				ev.instantiate();
				ev->set_index(touch[i].id);
				ev->set_position(in_points_arg[idx].pos);
				ev->set_relative(in_points_arg[idx].pos - touch[i].pos);
				ev->set_relative_screen_position(ev->get_relative());
				ev->set_pressure(in_points_arg[idx].pressure);
				ev->set_tilt(in_points_arg[idx].tilt);
				Input::get_singleton()->parse_input_event(ev);
				touch.write[i].pos = in_points_arg[idx].pos;
			}

		} break;
		case AMOTION_EVENT_ACTION_CANCEL: {
			_cancel_all_touch();
		} break;
		case AMOTION_EVENT_ACTION_UP: { //release
			_release_all_touch();
		} break;
		case AMOTION_EVENT_ACTION_POINTER_DOWN: { // add touch
			for (int i = 0; i < in_points_arg.size(); i++) {
				if (in_points_arg[i].id == in_pointer) {
					TouchPos tp = in_points_arg[i];
					touch.push_back(tp);

					Ref<InputEventScreenTouch> ev;
					ev.instantiate();

					ev->set_index(tp.id);
					ev->set_pressed(true);
					ev->set_position(tp.pos);
					Input::get_singleton()->parse_input_event(ev);

					break;
				}
			}
		} break;
		case AMOTION_EVENT_ACTION_POINTER_UP: { // remove touch
			for (int i = 0; i < touch.size(); i++) {
				if (touch[i].id == in_pointer) {
					Ref<InputEventScreenTouch> ev;
					ev.instantiate();
					ev->set_index(touch[i].id);
					ev->set_pressed(false);
					ev->set_position(touch[i].pos);
					Input::get_singleton()->parse_input_event(ev);
					touch.remove_at(i);

					break;
				}
			}
		} break;
	}
}

void AndroidInputHandler::_cancel_mouse_event_info(bool in_source_mouse_relative, bool in_emulated) {
	buttons_state = BitField<MouseButtonMask>();
	_parse_mouse_event_info(BitField<MouseButtonMask>(), false, true, false, in_source_mouse_relative, in_emulated);
	mouse_event_info.valid = false;
}

void AndroidInputHandler::_parse_mouse_event_info(BitField<MouseButtonMask> event_buttons_mask, bool in_pressed, bool in_canceled, bool in_double_click, bool in_source_mouse_relative, bool in_emulated) {
	if (!mouse_event_info.valid) {
		return;
	}

	Ref<InputEventMouseButton> ev;
	ev.instantiate();
	_set_key_modifier_state(ev, Key::NONE);
	if (in_source_mouse_relative) {
		ev->set_position(hover_prev_pos);
		ev->set_global_position(hover_prev_pos);
	} else {
		ev->set_position(mouse_event_info.pos);
		ev->set_global_position(mouse_event_info.pos);
		hover_prev_pos = mouse_event_info.pos;
	}
	ev->set_pressed(in_pressed);
	ev->set_canceled(in_canceled);
	BitField<MouseButtonMask> changed_button_mask = buttons_state.get_different(event_buttons_mask);

	buttons_state = event_buttons_mask;

	ev->set_button_index(_button_index_from_mask(changed_button_mask));
	ev->set_button_mask(event_buttons_mask);
	ev->set_double_click(in_double_click);
	if (in_emulated) {
		ev->set_device(InputEvent::DEVICE_ID_EMULATION);
	}
	Input::get_singleton()->parse_input_event(ev);
}

void AndroidInputHandler::_release_mouse_event_info(bool in_source_mouse_relative, bool in_emulated) {
	_parse_mouse_event_info(BitField<MouseButtonMask>(), false, false, false, in_source_mouse_relative, in_emulated);
	mouse_event_info.valid = false;
}

void AndroidInputHandler::process_mouse_event(int in_event_action, int in_event_android_buttons_mask, Point2 in_event_pos, Vector2 in_delta_arg, bool in_double_click, bool in_source_mouse_relative, float in_pressure, Vector2 in_tilt, bool in_emulated) {
	BitField<MouseButtonMask> event_buttons_mask = _android_button_mask_to_orblit_button_mask(in_event_android_buttons_mask);
	switch (in_event_action) {
		case AMOTION_EVENT_ACTION_HOVER_MOVE: // hover move
		case AMOTION_EVENT_ACTION_HOVER_ENTER: // hover enter
		case AMOTION_EVENT_ACTION_HOVER_EXIT: { // hover exit
			// https://developer.android.com/reference/android/view/MotionEvent.html#ACTION_HOVER_ENTER
			Ref<InputEventMouseMotion> ev;
			ev.instantiate();
			_set_key_modifier_state(ev, Key::NONE);
			ev->set_position(in_event_pos);
			ev->set_global_position(in_event_pos);
			ev->set_relative(in_event_pos - hover_prev_pos);
			ev->set_relative_screen_position(ev->get_relative());
			if (in_emulated) {
				ev->set_device(InputEvent::DEVICE_ID_EMULATION);
			}
			Input::get_singleton()->parse_input_event(ev);
			hover_prev_pos = in_event_pos;
		} break;

		case AMOTION_EVENT_ACTION_DOWN:
		case AMOTION_EVENT_ACTION_BUTTON_PRESS: {
			// Release any remaining touches or mouse event
			_release_mouse_event_info();
			if (!in_emulated) {
				// In case of emulation, preserve touch state so one can ignore the emulated mouse event and continue interacting via touch.
				// in_emulated = true, is set only for emulated right clicks.
				_release_all_touch();
			}

			mouse_event_info.valid = true;
			mouse_event_info.pos = in_event_pos;
			_parse_mouse_event_info(event_buttons_mask, true, false, in_double_click, in_source_mouse_relative, in_emulated);
		} break;

		case AMOTION_EVENT_ACTION_CANCEL: {
			_cancel_mouse_event_info(in_source_mouse_relative, in_emulated);
		} break;

		case AMOTION_EVENT_ACTION_UP:
		case AMOTION_EVENT_ACTION_BUTTON_RELEASE: {
			_release_mouse_event_info(in_source_mouse_relative, in_emulated);
		} break;

		case AMOTION_EVENT_ACTION_MOVE: {
			if (!in_source_mouse_relative && !mouse_event_info.valid) {
				return;
			}

			Ref<InputEventMouseMotion> ev;
			ev.instantiate();
			_set_key_modifier_state(ev, Key::NONE);
			if (in_source_mouse_relative) {
				ev->set_position(hover_prev_pos);
				ev->set_global_position(hover_prev_pos);
				ev->set_relative(in_event_pos);
				ev->set_relative_screen_position(in_event_pos);
			} else {
				ev->set_position(in_event_pos);
				ev->set_global_position(in_event_pos);
				ev->set_relative(in_event_pos - hover_prev_pos);
				ev->set_relative_screen_position(ev->get_relative());
				mouse_event_info.pos = in_event_pos;
				hover_prev_pos = in_event_pos;
			}
			ev->set_button_mask(event_buttons_mask);
			ev->set_pressure(in_pressure);
			ev->set_tilt(in_tilt);
			if (in_emulated) {
				ev->set_device(InputEvent::DEVICE_ID_EMULATION);
			}
			Input::get_singleton()->parse_input_event(ev);
		} break;

		case AMOTION_EVENT_ACTION_SCROLL: {
			Ref<InputEventMouseButton> ev;
			ev.instantiate();
			_set_key_modifier_state(ev, Key::NONE);
			if (in_source_mouse_relative) {
				ev->set_position(hover_prev_pos);
				ev->set_global_position(hover_prev_pos);
			} else {
				ev->set_position(in_event_pos);
				ev->set_global_position(in_event_pos);
			}
			ev->set_pressed(true);
			if (in_emulated) {
				ev->set_device(InputEvent::DEVICE_ID_EMULATION);
			}
			buttons_state = event_buttons_mask;
			if (in_delta_arg.y > 0) {
				_wheel_button_click(event_buttons_mask, ev, MouseButton::WHEEL_UP, in_delta_arg.y);
			} else if (in_delta_arg.y < 0) {
				_wheel_button_click(event_buttons_mask, ev, MouseButton::WHEEL_DOWN, -in_delta_arg.y);
			}

			if (in_delta_arg.x > 0) {
				_wheel_button_click(event_buttons_mask, ev, MouseButton::WHEEL_RIGHT, in_delta_arg.x);
			} else if (in_delta_arg.x < 0) {
				_wheel_button_click(event_buttons_mask, ev, MouseButton::WHEEL_LEFT, -in_delta_arg.x);
			}
		} break;
	}
}

void AndroidInputHandler::_wheel_button_click(BitField<MouseButtonMask> event_buttons_mask, const Ref<InputEventMouseButton> &ev, MouseButton wheel_button, float factor) {
	Ref<InputEventMouseButton> evd = ev->duplicate();
	_set_key_modifier_state(evd, Key::NONE);
	evd->set_button_index(wheel_button);
	evd->set_button_mask(event_buttons_mask.get_different(mouse_button_to_mask(wheel_button)));
	evd->set_factor(factor);
	Input::get_singleton()->parse_input_event(evd);
	Ref<InputEventMouseButton> evdd = evd->duplicate();
	evdd->set_pressed(false);
	evdd->set_button_mask(event_buttons_mask);
	Input::get_singleton()->parse_input_event(evdd);
}

void AndroidInputHandler::process_magnify(Point2 in_pos_arg, float in_factor) {
	Ref<InputEventMagnifyGesture> magnify_event;
	magnify_event.instantiate();
	_set_key_modifier_state(magnify_event, Key::NONE);
	magnify_event->set_position(in_pos_arg);
	magnify_event->set_factor(in_factor);
	Input::get_singleton()->parse_input_event(magnify_event);
}

void AndroidInputHandler::process_pan(Point2 in_pos_arg, Vector2 in_delta_arg) {
	Ref<InputEventPanGesture> pan_event;
	pan_event.instantiate();
	_set_key_modifier_state(pan_event, Key::NONE);
	pan_event->set_position(in_pos_arg);
	pan_event->set_delta(in_delta_arg);
	Input::get_singleton()->parse_input_event(pan_event);
}

MouseButton AndroidInputHandler::_button_index_from_mask(BitField<MouseButtonMask> button_mask) {
	switch (button_mask) {
		case MouseButtonMask::LEFT:
			return MouseButton::LEFT;
		case MouseButtonMask::RIGHT:
			return MouseButton::RIGHT;
		case MouseButtonMask::MIDDLE:
			return MouseButton::MIDDLE;
		case MouseButtonMask::MB_XBUTTON1:
			return MouseButton::MB_XBUTTON1;
		case MouseButtonMask::MB_XBUTTON2:
			return MouseButton::MB_XBUTTON2;
		default:
			return MouseButton::NONE;
	}
}

BitField<MouseButtonMask> AndroidInputHandler::_android_button_mask_to_orblit_button_mask(int android_button_mask) {
	BitField<MouseButtonMask> orblit_button_mask = MouseButtonMask::NONE;
	if (android_button_mask & AMOTION_EVENT_BUTTON_PRIMARY) {
		orblit_button_mask.set_flag(MouseButtonMask::LEFT);
	}
	if (android_button_mask & AMOTION_EVENT_BUTTON_SECONDARY) {
		orblit_button_mask.set_flag(MouseButtonMask::RIGHT);
	}
	if (android_button_mask & AMOTION_EVENT_BUTTON_TERTIARY) {
		orblit_button_mask.set_flag(MouseButtonMask::MIDDLE);
	}
	if (android_button_mask & AMOTION_EVENT_BUTTON_BACK) {
		orblit_button_mask.set_flag(MouseButtonMask::MB_XBUTTON1);
	}
	if (android_button_mask & AMOTION_EVENT_BUTTON_FORWARD) {
		orblit_button_mask.set_flag(MouseButtonMask::MB_XBUTTON2);
	}

	return orblit_button_mask;
}

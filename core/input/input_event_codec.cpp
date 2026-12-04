/**************************************************************************/
/*  input_event_codec.cpp                                                 */

#include "input_event_codec.h"

#include "core/input/input.h"
#include "core/io/marshalls.h"

enum class BoolShift : uint8_t {
	SHIFT = 0,
	CTRL,
	ALT,
	META,
	ECHO,
	PRESSED,
	DOUBLE_CLICK,
	PEN_INVERTED,
};

// cast operator for BoolShift to uint8_t
inline uint8_t operator<<(uint8_t in_left_arg, BoolShift in_right_arg) {
	return in_left_arg << static_cast<uint8_t>(in_right_arg);
}

uint8_t encode_key_modifier_state(Ref<InputEventWithModifiers> in_event) {
	uint8_t bools = 0;
	bools |= (uint8_t)in_event->is_shift_pressed() << BoolShift::SHIFT;
	bools |= (uint8_t)in_event->is_ctrl_pressed() << BoolShift::CTRL;
	bools |= (uint8_t)in_event->is_alt_pressed() << BoolShift::ALT;
	bools |= (uint8_t)in_event->is_meta_pressed() << BoolShift::META;
	return bools;
}

void decode_key_modifier_state(uint8_t in_bools, Ref<InputEventWithModifiers> in_event) {
	in_event->set_shift_pressed(in_bools & (1 << BoolShift::SHIFT));
	in_event->set_ctrl_pressed(in_bools & (1 << BoolShift::CTRL));
	in_event->set_alt_pressed(in_bools & (1 << BoolShift::ALT));
	in_event->set_meta_pressed(in_bools & (1 << BoolShift::META));
}

int encode_vector2(const Vector2 &in_vector, uint8_t *in_data_arg) {
	in_data_arg += encode_float(in_vector.x, in_data_arg);
	encode_float(in_vector.y, in_data_arg);
	return sizeof(float) * 2;
}

const uint8_t *decode_vector2(Vector2 &out_vector_arg, const uint8_t *in_data_arg) {
	out_vector_arg.x = decode_float(in_data_arg);
	in_data_arg += sizeof(float);
	out_vector_arg.y = decode_float(in_data_arg);
	in_data_arg += sizeof(float);
	return in_data_arg;
}

void encode_input_event_key(const Ref<InputEventKey> &in_event, PackedByteArray &out_data_arg) {
	out_data_arg.resize(19);

	uint8_t *data = out_data_arg.ptrw();
	*data = (uint8_t)InputEventType::KEY;
	data++;
	uint8_t bools = encode_key_modifier_state(in_event);
	bools |= (uint8_t)in_event->is_echo() << BoolShift::ECHO;
	bools |= (uint8_t)in_event->is_pressed() << BoolShift::PRESSED;
	*data = bools;
	data++;
	data += encode_uint32((uint32_t)in_event->get_keycode(), data);
	data += encode_uint32((uint32_t)in_event->get_physical_keycode(), data);
	data += encode_uint32((uint32_t)in_event->get_key_label(), data);
	data += encode_uint32(in_event->get_unicode(), data);
	*data = (uint8_t)in_event->get_location();
	data++;

	// Assert we had enough space.
	ASSERT_IN_DEV_BUILD(out_data_arg.size() >= (data - out_data_arg.ptrw()));
}

Error decode_input_event_key(const PackedByteArray &in_data_arg, Ref<InputEventKey> &out_event) {
	const uint8_t *data = in_data_arg.ptr();
	ASSERT_IN_DEV_BUILD(static_cast<InputEventType>(*data) == InputEventType::KEY);
	data++; // Skip event type.

	uint8_t bools = *data;
	data++;
	decode_key_modifier_state(bools, out_event);
	out_event->set_echo(bools & (1 << BoolShift::ECHO));
	out_event->set_pressed(bools & (1 << BoolShift::PRESSED));

	Key keycode = (Key)decode_uint32(data);
	data += sizeof(uint32_t);
	Key physical_keycode = (Key)decode_uint32(data);
	data += sizeof(uint32_t);
	Key key_label = (Key)decode_uint32(data);
	data += sizeof(uint32_t);
	char32_t unicode = (char32_t)decode_uint32(data);
	data += sizeof(uint32_t);
	KeyLocation location = (KeyLocation)*data;

	out_event->set_keycode(keycode);
	out_event->set_physical_keycode(physical_keycode);
	out_event->set_key_label(key_label);
	out_event->set_unicode(unicode);
	out_event->set_location(location);

	return OK;
}

void encode_input_event_mouse_button(const Ref<InputEventMouseButton> &in_event, PackedByteArray &out_data_arg) {
	out_data_arg.resize(12);

	uint8_t *data = out_data_arg.ptrw();
	*data = (uint8_t)InputEventType::MOUSE_BUTTON;
	data++;

	uint8_t bools = encode_key_modifier_state(in_event);
	bools |= (uint8_t)in_event->is_pressed() << BoolShift::PRESSED;
	bools |= (uint8_t)in_event->is_double_click() << BoolShift::DOUBLE_CLICK;
	*data = bools;
	data++;

	*data = (uint8_t)in_event->get_button_index();
	data++;

	// Rather than use encode_variant, we explicitly encode the Vector2,
	// so decoding is easier. Specifically, we don't have to perform additional error
	// checking for decoding the variant and then checking the variant type.
	data += encode_vector2(in_event->get_position(), data);
	*data = (uint8_t)in_event->get_button_mask();
	data++;

	// Assert we had enough space.
	ASSERT_IN_DEV_BUILD(out_data_arg.size() >= (data - out_data_arg.ptrw()));
}

Error decode_input_event_mouse_button(const PackedByteArray &in_data_arg, Ref<InputEventMouseButton> &out_event) {
	const uint8_t *data = in_data_arg.ptr();
	ASSERT_IN_DEV_BUILD(static_cast<InputEventType>(*data) == InputEventType::MOUSE_BUTTON);
	data++; // Skip event type.

	uint8_t bools = *data;
	data++;
	decode_key_modifier_state(bools, out_event);
	out_event->set_pressed(bools & (1 << BoolShift::PRESSED));
	out_event->set_double_click(bools & (1 << BoolShift::DOUBLE_CLICK));

	out_event->set_button_index((MouseButton)*data);
	data++;

	Vector2 pos;
	data = decode_vector2(pos, data);
	out_event->set_position(pos);
	out_event->set_global_position(pos); // these are the same
	BitField<MouseButtonMask> button_mask = (MouseButtonMask)*data;
	out_event->set_button_mask(button_mask);

	return OK;
}

void encode_input_event_mouse_motion(const Ref<InputEventMouseMotion> &in_event, PackedByteArray &out_data_arg) {
	out_data_arg.resize(31);

	uint8_t *data = out_data_arg.ptrw();
	*data = (uint8_t)InputEventType::MOUSE_MOTION;
	data++;

	uint8_t bools = encode_key_modifier_state(in_event);
	bools |= (uint8_t)in_event->get_pen_inverted() << BoolShift::PEN_INVERTED;
	*data = bools;
	data++;

	// Rather than use encode_variant, we explicitly encode the Vector2,
	// so decoding is easier. Specifically, we don't have to perform additional error
	// checking for decoding the variant and then checking the variant type.
	data += encode_vector2(in_event->get_position(), data);
	data += encode_float(in_event->get_pressure(), data);
	data += encode_vector2(in_event->get_tilt(), data);
	data += encode_vector2(in_event->get_relative(), data);
	*data = (uint8_t)in_event->get_button_mask();
	data++;

	// Assert we had enough space.
	ASSERT_IN_DEV_BUILD(out_data_arg.size() >= (data - out_data_arg.ptrw()));
}

void decode_input_event_mouse_motion(const PackedByteArray &in_data_arg, Ref<InputEventMouseMotion> &out_event) {
	Input *input = Input::get_singleton();

	const uint8_t *data = in_data_arg.ptr();
	ASSERT_IN_DEV_BUILD(static_cast<InputEventType>(*data) == InputEventType::MOUSE_MOTION);
	data++; // Skip event type.

	uint8_t bools = *data;
	data++;
	decode_key_modifier_state(bools, out_event);
	out_event->set_pen_inverted(bools & (1 << BoolShift::PEN_INVERTED));

	{
		Vector2 pos;
		data = decode_vector2(pos, data);
		out_event->set_position(pos);
		out_event->set_global_position(pos); // these are the same
	}
	out_event->set_pressure(decode_float(data));
	data += sizeof(float);
	{
		Vector2 tilt;
		data = decode_vector2(tilt, data);
		out_event->set_tilt(tilt);
	}
	out_event->set_velocity(input->get_last_mouse_velocity());
	out_event->set_screen_velocity(input->get_last_mouse_screen_velocity());
	{
		Vector2 relative;
		data = decode_vector2(relative, data);
		out_event->set_relative(relative);
		out_event->set_relative_screen_position(relative);
	}
	BitField<MouseButtonMask> button_mask = (MouseButtonMask)*data;
	out_event->set_button_mask(button_mask);
	data++;

	// Assert we had enough space.
	ASSERT_IN_DEV_BUILD(in_data_arg.size() >= (data - in_data_arg.ptr()));
}

void encode_input_event_joypad_button(const Ref<InputEventJoypadButton> &in_event, PackedByteArray &out_data_arg) {
	out_data_arg.resize(11);

	uint8_t *data = out_data_arg.ptrw();
	*data = (uint8_t)InputEventType::JOY_BUTTON;
	data++;

	uint8_t bools = 0;
	bools |= (uint8_t)in_event->is_pressed() << BoolShift::PRESSED;
	*data = bools;
	data++;

	data += encode_uint64(in_event->get_device(), data);
	*data = (uint8_t)in_event->get_button_index();
	data++;

	// Assert we had enough space.
	ASSERT_IN_DEV_BUILD(out_data_arg.size() >= (data - out_data_arg.ptrw()));
}

void decode_input_event_joypad_button(const PackedByteArray &in_data_arg, Ref<InputEventJoypadButton> &out_event) {
	const uint8_t *data = in_data_arg.ptr();
	ASSERT_IN_DEV_BUILD(static_cast<InputEventType>(*data) == InputEventType::JOY_BUTTON);
	data++; // Skip event type.

	uint8_t bools = *data;
	data++;
	out_event->set_pressed(bools & (1 << BoolShift::PRESSED));
	out_event->set_device(decode_uint64(data));
	data += sizeof(uint64_t);
	out_event->set_button_index((JoyButton)*data);
	data++;

	// Assert we had enough space.
	ASSERT_IN_DEV_BUILD(in_data_arg.size() >= (data - in_data_arg.ptr()));
}

void encode_input_event_joypad_motion(const Ref<InputEventJoypadMotion> &in_event, PackedByteArray &out_data_arg) {
	out_data_arg.resize(14);

	uint8_t *data = out_data_arg.ptrw();
	*data = (uint8_t)InputEventType::JOY_MOTION;
	data++;

	data += encode_uint64(in_event->get_device(), data);
	*data = (uint8_t)in_event->get_axis();
	data++;
	data += encode_float(in_event->get_axis_value(), data);

	// Assert we had enough space.
	ASSERT_IN_DEV_BUILD(out_data_arg.size() >= (data - out_data_arg.ptrw()));
}

void decode_input_event_joypad_motion(const PackedByteArray &in_data_arg, Ref<InputEventJoypadMotion> &out_event) {
	const uint8_t *data = in_data_arg.ptr();
	ASSERT_IN_DEV_BUILD(static_cast<InputEventType>(*data) == InputEventType::JOY_MOTION);
	data++; // Skip event type.

	out_event->set_device(decode_uint64(data));
	data += sizeof(uint64_t);
	out_event->set_axis((JoyAxis)*data);
	data++;
	out_event->set_axis_value(decode_float(data));
	data += sizeof(float);

	// Assert we had enough space.
	ASSERT_IN_DEV_BUILD(in_data_arg.size() >= (data - in_data_arg.ptr()));
}

void encode_input_event_gesture_pan(const Ref<InputEventPanGesture> &in_event, PackedByteArray &out_data_arg) {
	out_data_arg.resize(18);

	uint8_t *data = out_data_arg.ptrw();
	*data = (uint8_t)InputEventType::PAN_GESTURE;
	data++;

	uint8_t bools = encode_key_modifier_state(in_event);
	*data = bools;
	data++;
	data += encode_vector2(in_event->get_position(), data);
	data += encode_vector2(in_event->get_delta(), data);

	// Assert we had enough space.
	ASSERT_IN_DEV_BUILD(out_data_arg.size() >= (data - out_data_arg.ptrw()));
}

void decode_input_event_gesture_pan(const PackedByteArray &in_data_arg, Ref<InputEventPanGesture> &out_event) {
	const uint8_t *data = in_data_arg.ptr();
	ASSERT_IN_DEV_BUILD(static_cast<InputEventType>(*data) == InputEventType::PAN_GESTURE);
	data++; // Skip event type.

	uint8_t bools = *data;
	data++;
	decode_key_modifier_state(bools, out_event);

	Vector2 pos;
	data = decode_vector2(pos, data);
	out_event->set_position(pos);
	Vector2 delta;
	data = decode_vector2(delta, data);
	out_event->set_delta(delta);

	// Assert we had enough space.
	ASSERT_IN_DEV_BUILD(in_data_arg.size() >= (data - in_data_arg.ptr()));
}

void encode_input_event_gesture_magnify(const Ref<InputEventMagnifyGesture> &in_event, PackedByteArray &out_data_arg) {
	out_data_arg.resize(14);

	uint8_t *data = out_data_arg.ptrw();
	*data = (uint8_t)InputEventType::MAGNIFY_GESTURE;
	data++;

	uint8_t bools = encode_key_modifier_state(in_event);
	*data = bools;
	data++;
	data += encode_vector2(in_event->get_position(), data);
	data += encode_float(in_event->get_factor(), data);

	// Assert we had enough space.
	ASSERT_IN_DEV_BUILD(out_data_arg.size() >= (data - out_data_arg.ptrw()));
}

void decode_input_event_gesture_magnify(const PackedByteArray &in_data_arg, Ref<InputEventMagnifyGesture> &out_event) {
	const uint8_t *data = in_data_arg.ptr();
	ASSERT_IN_DEV_BUILD(static_cast<InputEventType>(*data) == InputEventType::MAGNIFY_GESTURE);
	data++; // Skip event type.

	uint8_t bools = *data;
	data++;
	decode_key_modifier_state(bools, out_event);

	Vector2 pos;
	data = decode_vector2(pos, data);
	out_event->set_position(pos);
	out_event->set_factor(decode_float(data));
	data += sizeof(float);

	// Assert we had enough space.
	ASSERT_IN_DEV_BUILD(in_data_arg.size() >= (data - in_data_arg.ptr()));
}

bool encode_input_event(const Ref<InputEvent> &in_event, PackedByteArray &out_data_arg) {
	switch (in_event->get_type()) {
		case InputEventType::KEY:
			encode_input_event_key(in_event, out_data_arg);
			break;
		case InputEventType::MOUSE_BUTTON:
			encode_input_event_mouse_button(in_event, out_data_arg);
			break;
		case InputEventType::MOUSE_MOTION:
			encode_input_event_mouse_motion(in_event, out_data_arg);
			break;
		case InputEventType::JOY_MOTION:
			encode_input_event_joypad_motion(in_event, out_data_arg);
			break;
		case InputEventType::JOY_BUTTON:
			encode_input_event_joypad_button(in_event, out_data_arg);
			break;
		case InputEventType::MAGNIFY_GESTURE:
			encode_input_event_gesture_magnify(in_event, out_data_arg);
			break;
		case InputEventType::PAN_GESTURE:
			encode_input_event_gesture_pan(in_event, out_data_arg);
			break;
		default:
			return false;
	}
	return true;
}

void decode_input_event(const PackedByteArray &in_data_arg, Ref<InputEvent> &out_event) {
	const uint8_t *data = in_data_arg.ptr();

	switch (static_cast<InputEventType>(*data)) {
		case InputEventType::KEY: {
			Ref<InputEventKey> event;
			event.instantiate();
			decode_input_event_key(in_data_arg, event);
			out_event = event;
		} break;
		case InputEventType::MOUSE_BUTTON: {
			Ref<InputEventMouseButton> event;
			event.instantiate();
			decode_input_event_mouse_button(in_data_arg, event);
			out_event = event;
		} break;
		case InputEventType::MOUSE_MOTION: {
			Ref<InputEventMouseMotion> event;
			event.instantiate();
			decode_input_event_mouse_motion(in_data_arg, event);
			out_event = event;
		} break;
		case InputEventType::JOY_BUTTON: {
			Ref<InputEventJoypadButton> event;
			event.instantiate();
			decode_input_event_joypad_button(in_data_arg, event);
			out_event = event;
		} break;
		case InputEventType::JOY_MOTION: {
			Ref<InputEventJoypadMotion> event;
			event.instantiate();
			decode_input_event_joypad_motion(in_data_arg, event);
			out_event = event;
		} break;
		case InputEventType::PAN_GESTURE: {
			Ref<InputEventPanGesture> event;
			event.instantiate();
			decode_input_event_gesture_pan(in_data_arg, event);
			out_event = event;
		} break;
		case InputEventType::MAGNIFY_GESTURE: {
			Ref<InputEventMagnifyGesture> event;
			event.instantiate();
			decode_input_event_gesture_magnify(in_data_arg, event);
			out_event = event;
		} break;
		default: {
			PRINT_WARNING(vformat("Unknown event type %d.", static_cast<int>(*data)));
		} break;
	}
}

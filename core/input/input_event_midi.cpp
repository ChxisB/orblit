/**************************************************************************/
/*  input_event_midi.cpp                                                  */

#include "core/input/input_event.h"
#include "core/object/class_registry.h"

String InputEventMIDI::as_text() const {
	return vformat(RTR("MIDI Input on Channel=%s Message=%s"), itos(channel), itos((int64_t)message));
}

String InputEventMIDI::_to_string() {
	// Each message names only the fields it carries.
	switch (message) {
		case MIDIMessage::NOTE_ON:
			return vformat("InputEventMIDI: Note On: channel=%d, pitch=%d, velocity=%d", channel, pitch, velocity);
		case MIDIMessage::NOTE_OFF:
			return vformat("InputEventMIDI: Note Off: channel=%d, pitch=%d, velocity=%d", channel, pitch, velocity);
		case MIDIMessage::PITCH_BEND:
			return vformat("InputEventMIDI: Pitch Bend: channel=%d, pitch=%d", channel, pitch);
		case MIDIMessage::CHANNEL_PRESSURE:
			return vformat("InputEventMIDI: Channel Pressure: channel=%d, pressure=%d", channel, pressure);
		case MIDIMessage::CONTROL_CHANGE:
			return vformat("InputEventMIDI: Control Change: channel=%d, controller_number=%d, controller_value=%d", channel, controller_number, controller_value);
		default:
			return "InputEventMIDI: " + vformat("channel=%d, message=%d, pitch=%d, velocity=%d, pressure=%d, controller_number=%d, controller_value=%d, instrument=%d", channel, message, pitch, velocity, pressure, controller_number, controller_value, instrument);
	}
}

void InputEventMIDI::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_channel", "channel"), &InputEventMIDI::set_channel);
	ClassRegistry::bind_method(D_METHOD("get_channel"), &InputEventMIDI::get_channel);
	ClassRegistry::bind_method(D_METHOD("set_message", "message"), &InputEventMIDI::set_message);
	ClassRegistry::bind_method(D_METHOD("get_message"), &InputEventMIDI::get_message);
	ClassRegistry::bind_method(D_METHOD("set_pitch", "pitch"), &InputEventMIDI::set_pitch);
	ClassRegistry::bind_method(D_METHOD("get_pitch"), &InputEventMIDI::get_pitch);
	ClassRegistry::bind_method(D_METHOD("set_velocity", "velocity"), &InputEventMIDI::set_velocity);
	ClassRegistry::bind_method(D_METHOD("get_velocity"), &InputEventMIDI::get_velocity);
	ClassRegistry::bind_method(D_METHOD("set_instrument", "instrument"), &InputEventMIDI::set_instrument);
	ClassRegistry::bind_method(D_METHOD("get_instrument"), &InputEventMIDI::get_instrument);
	ClassRegistry::bind_method(D_METHOD("set_pressure", "pressure"), &InputEventMIDI::set_pressure);
	ClassRegistry::bind_method(D_METHOD("get_pressure"), &InputEventMIDI::get_pressure);
	ClassRegistry::bind_method(D_METHOD("set_controller_number", "controller_number"), &InputEventMIDI::set_controller_number);
	ClassRegistry::bind_method(D_METHOD("get_controller_number"), &InputEventMIDI::get_controller_number);
	ClassRegistry::bind_method(D_METHOD("set_controller_value", "controller_value"), &InputEventMIDI::set_controller_value);
	ClassRegistry::bind_method(D_METHOD("get_controller_value"), &InputEventMIDI::get_controller_value);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "channel"), "set_channel", "get_channel");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "message"), "set_message", "get_message");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "pitch"), "set_pitch", "get_pitch");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "velocity"), "set_velocity", "get_velocity");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "instrument"), "set_instrument", "get_instrument");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "pressure"), "set_pressure", "get_pressure");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "controller_number"), "set_controller_number", "get_controller_number");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "controller_value"), "set_controller_value", "get_controller_value");
}

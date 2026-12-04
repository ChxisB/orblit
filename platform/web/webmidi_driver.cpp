/**************************************************************************/
/*  webmidi_driver.cpp                                                    */

#include "webmidi_driver.h"

#include "midi.h"

#ifdef PROXY_TO_PTHREAD_ENABLED
#include "core/object/callable_mp.h"
#endif

MIDIDriverWebMidi *MIDIDriverWebMidi::get_singleton() {
	return static_cast<MIDIDriverWebMidi *>(MIDIDriver::get_singleton());
}

Error MIDIDriverWebMidi::open() {
	Error error = (Error)orblit_js_webmidi_open_midi_inputs(&MIDIDriverWebMidi::set_input_names_callback, &MIDIDriverWebMidi::on_midi_message, _event_buffer, MIDIDriverWebMidi::MAX_EVENT_BUFFER_LENGTH);
	if (error == ERR_UNAVAILABLE) {
		PRINT_ERROR("Web MIDI is not supported on this browser.");
	}
	return error;
}

void MIDIDriverWebMidi::close() {
	get_singleton()->connected_input_names.clear();
	orblit_js_webmidi_close_midi_inputs();
}

MIDIDriverWebMidi::~MIDIDriverWebMidi() {
	close();
}

void MIDIDriverWebMidi::set_input_names_callback(int in_size_arg, const char **in_input_names) {
	Vector<String> input_names;
	for (int i = 0; i < in_size_arg; i++) {
		input_names.append(String::utf8(in_input_names[i]));
	}
#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(MIDIDriverWebMidi::_set_input_names_callback).call_deferred(input_names);
		return;
	}
#endif

	_set_input_names_callback(input_names);
}

void MIDIDriverWebMidi::_set_input_names_callback(const Vector<String> &in_input_names) {
	get_singleton()->connected_input_names.clear();
	for (const String &input_name : in_input_names) {
		get_singleton()->connected_input_names.push_back(input_name);
	}
}

void MIDIDriverWebMidi::on_midi_message(int in_device_index, int in_status, const uint8_t *in_data_arg, int in_data_len) {
	PackedByteArray data;
	data.resize(in_data_len);
	uint8_t *data_ptr = data.ptrw();
	for (int i = 0; i < in_data_len; i++) {
		data_ptr[i] = in_data_arg[i];
	}
#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(MIDIDriverWebMidi::_on_midi_message).call_deferred(in_device_index, in_status, data, in_data_len);
		return;
	}
#endif
	_on_midi_message(in_device_index, in_status, data, in_data_len);
}

void MIDIDriverWebMidi::_on_midi_message(int in_device_index, int in_status, const PackedByteArray &in_data_arg, int in_data_len) {
	MIDIDriver::send_event(in_device_index, in_status, in_data_arg.ptr(), in_data_len);
}

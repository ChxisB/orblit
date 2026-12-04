/**************************************************************************/
/*  webmidi_driver.h                                                      */

#pragma once

#include "js.h"

#include "core/os/midi_driver.h"

class MIDIDriverWebMidi : public MIDIDriver {
private:
	static const int MAX_EVENT_BUFFER_LENGTH = 2;
	uint8_t _event_buffer[MAX_EVENT_BUFFER_LENGTH];

public:
	// Override return type to make writing static callbacks less tedious.
	static MIDIDriverWebMidi *get_singleton();

	virtual Error open() override;
	virtual void close() override final;

	MIDIDriverWebMidi() = default;
	virtual ~MIDIDriverWebMidi();

	WASM_EXPORT static void set_input_names_callback(int in_size_arg, const char **in_input_names);
	static void _set_input_names_callback(const Vector<String> &in_input_names);

	WASM_EXPORT static void on_midi_message(int in_device_index, int in_status, const uint8_t *in_data_arg, int in_data_len);
	static void _on_midi_message(int in_device_index, int in_status, const PackedByteArray &in_data_arg, int in_data_len);
};

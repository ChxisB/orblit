/**************************************************************************/
/*  midi.h                                                                */

#pragma once

#include <cstdint>

#ifdef __cplusplus
extern "C" {
#endif

extern int orblit_js_webmidi_open_midi_inputs(
		void (*in_callback)(int in_size_arg, const char **in_connected_input_names),
		void (*in_on_midi_message)(int in_device_index, int in_status, const uint8_t *in_data_arg, int in_data_len),
		const uint8_t *in_data_buffer,
		const int in_data_buffer_len);

extern void orblit_js_webmidi_close_midi_inputs();

#ifdef __cplusplus
}
#endif

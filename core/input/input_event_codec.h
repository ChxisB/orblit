/**************************************************************************/
/*  input_event_codec.h                                                   */

#pragma once

#include "core/input/input_event.h"

/**
 * Encodes the input event as a byte array.
 *
 * Returns `true` if the event was successfully encoded, `false` otherwise.
 */
bool encode_input_event(const Ref<InputEvent> &in_event, PackedByteArray &out_data_arg);
void decode_input_event(const PackedByteArray &in_data_arg, Ref<InputEvent> &out_event);

void encode_input_event_key(const Ref<InputEventKey> &in_event, PackedByteArray &out_data_arg);
void encode_input_event_mouse_button(const Ref<InputEventMouseButton> &in_event, PackedByteArray &out_data_arg);
void encode_input_event_mouse_motion(const Ref<InputEventMouseMotion> &in_event, PackedByteArray &out_data_arg);
void encode_input_event_joypad_button(const Ref<InputEventJoypadButton> &in_event, PackedByteArray &out_data_arg);
void encode_input_event_joypad_motion(const Ref<InputEventJoypadMotion> &in_event, PackedByteArray &out_data_arg);
void encode_input_event_gesture_pan(const Ref<InputEventPanGesture> &in_event, PackedByteArray &out_data_arg);
void encode_input_event_gesture_magnify(const Ref<InputEventMagnifyGesture> &in_event, PackedByteArray &out_data_arg);

/**************************************************************************/
/*  binding_codec.h                                                       */

#pragma once

#include "core/input/input_event.h"
#include "core/variant/dictionary.h"

// Keys, mouse buttons, joypad buttons and joypad axes are the kinds a player can bind. Touch, gestures and
// mouse motion are left alone by the rebinder.
[[nodiscard]] bool is_bindable(const Ref<InputEvent> &in_event);

// Turns a raw device event into the event the input map stores. Returns null unless the event is a fresh press.
// A key keeps its physical code only, so a keyboard layout does not move WASD. An axis keeps its direction only
// and counts once it passes in_axis_threshold.
[[nodiscard]] Ref<InputEvent> make_binding(const Ref<InputEvent> &in_event, float in_axis_threshold);

// Plain data for a save file. An event the codec does not know gives an empty dictionary.
[[nodiscard]] Dictionary encode_binding(const Ref<InputEvent> &in_event);

// Null when the dictionary is not a binding that encode_binding could have written.
[[nodiscard]] Ref<InputEvent> decode_binding(const Dictionary &in_data_arg);

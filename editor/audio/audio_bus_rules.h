/**************************************************************************/
/*  audio_bus_rules.h                                                     */

#pragma once

#include "core/containers/local_vector.h"
#include "core/string/ustring.h"

// The arithmetic of the audio bus dock, free of widgets so it can be tested.
namespace audio_bus_rules {

// Volume sliders run from 0 to 1. The curve is linear at both ends and a cube between them,
// which approximates the taper of a logarithmic potentiometer.
[[nodiscard]] float normalized_to_db(float in_normalized);
// The inverse of normalized_to_db(). Change the two together.
[[nodiscard]] float db_to_normalized(float in_db);

[[nodiscard]] String volume_text(float in_db);

// The dB scale beside the meters labels only some of its notches.
[[nodiscard]] bool is_labeled_notch(float in_db);
[[nodiscard]] String notch_text(float in_db);

// `in_wanted`, or `in_wanted` with the first number that no bus in `in_taken` uses.
[[nodiscard]] String unused_bus_name(const String &in_wanted, const LocalVector<String> &in_taken);

// Where a dragged effect lands when dropped on slot `in_target`. `in_vacated` is the slot it
// leaves on the same bus, or -1 when it comes from another bus.
[[nodiscard]] int effect_drop_position(int in_target, bool in_below, int in_vacated);

struct BusMove {
	int bus = 0;
	int to_index = 0;
};

// The move_bus() call that reverts move_bus(in_move.bus, in_move.to_index).
[[nodiscard]] BusMove reverse_of(const BusMove &in_move);

} // namespace audio_bus_rules

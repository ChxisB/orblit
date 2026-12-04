/**************************************************************************/
/*  audio_bus_actions.h                                                   */

#pragma once

#include "core/string/ustring.h"
#include "systems/audio/audio_system.h"

// Undoable edits of the audio bus layout. `in_view` is the dock that redraws afterwards: its
// `_update_bus` and `_update_sends` methods run after both the edit and its undo.
namespace audio_bus_actions {

enum class BusFlag {
	SOLO,
	MUTE,
	BYPASS,
};

struct EffectMove {
	int from_bus = 0;
	int effect = 0;
	int to_bus = 0;
	int paste_at = -1; // -1 appends.
};

void rename(Object *in_view, int in_bus, const String &in_name);
// Successive volume changes merge into one history step, so a drag undoes at once.
void set_volume(Object *in_view, int in_bus, float in_db);
void set_flag(Object *in_view, int in_bus, BusFlag in_flag, bool in_on);
void set_send(Object *in_view, int in_bus, const String &in_send);
void reset_volume(Object *in_view, int in_bus);

void add_effect(Object *in_view, int in_bus, const Ref<AudioEffect> &in_effect);
void set_effect_enabled(Object *in_view, int in_bus, int in_effect, bool in_enabled);
void delete_effect(Object *in_view, int in_bus, int in_effect);
void move_effect(Object *in_view, const EffectMove &in_move);

void add_bus();
void delete_bus(int in_bus);
void duplicate_bus(Object *in_view, int in_bus);
void move_bus(int in_bus, int in_to_index);

} // namespace audio_bus_actions

/**************************************************************************/
/*  audio_bus_actions.cpp                                                 */

#include "audio_bus_actions.h"

#include "core/object/undo_redo.h"
#include "editor/audio/audio_bus_rules.h"
#include "editor/editor_undo_redo_manager.h"

namespace audio_bus_actions {

// One setter of the audio system, with the value to set and the value it replaces.
template <typename T, typename U>
static void audio_bus_record_value(const StringName &in_setter, int in_bus, const T &in_value, const U &in_previous) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->add_do_method(AudioSystem::get_singleton(), in_setter, in_bus, in_value);
	history->add_undo_method(AudioSystem::get_singleton(), in_setter, in_bus, in_previous);
}

static void audio_bus_record_redraw(Object *in_view, int in_bus) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->add_do_method(in_view, "_update_bus", in_bus);
	history->add_undo_method(in_view, "_update_bus", in_bus);
}

static void audio_bus_commit(Object *in_view, int in_bus) {
	audio_bus_record_redraw(in_view, in_bus);
	EditorUndoRedoManager::get_singleton()->commit_action();
}

// Hands `record` every call that gives bus `in_target` the settings and effects of `in_source`.
template <typename Record>
static void audio_bus_replay_settings(int in_source, int in_target, const String &in_name, Record record) {
	AudioSystem *audio = AudioSystem::get_singleton();
	record("set_bus_name", in_target, in_name);
	record("set_bus_volume_db", in_target, audio->get_bus_volume_db(in_source));
	record("set_bus_send", in_target, audio->get_bus_send(in_source));
	record("set_bus_solo", in_target, audio->is_bus_solo(in_source));
	record("set_bus_mute", in_target, audio->is_bus_mute(in_source));
	record("set_bus_bypass_effects", in_target, audio->is_bus_bypassing_effects(in_source));
	for (int i = 0; i < audio->get_bus_effect_count(in_source); i++) {
		record("add_bus_effect", in_target, audio->get_bus_effect(in_source, i));
		record("set_bus_effect_enabled", in_target, i, audio->is_bus_effect_enabled(in_source, i));
	}
}

void rename(Object *in_view, int in_bus, const String &in_name) {
	AudioSystem *audio = AudioSystem::get_singleton();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	const StringName current = audio->get_bus_name(in_bus);

	history->create_action(TTR("Rename Audio Bus"));
	audio_bus_record_value("set_bus_name", in_bus, in_name, current);
	// Sends refer to buses by name, so they follow the rename.
	for (int i = 0; i < audio->get_bus_count(); i++) {
		if (audio->get_bus_send(i) == current) {
			audio_bus_record_value("set_bus_send", i, in_name, current);
		}
	}
	audio_bus_record_redraw(in_view, in_bus);
	history->add_do_method(in_view, "_update_sends");
	history->add_undo_method(in_view, "_update_sends");
	history->commit_action();
}

void set_volume(Object *in_view, int in_bus, float in_db) {
	EditorUndoRedoManager::get_singleton()->create_action(TTR("Change Audio Bus Volume"), UndoRedo::MERGE_ENDS);
	audio_bus_record_value("set_bus_volume_db", in_bus, in_db, AudioSystem::get_singleton()->get_bus_volume_db(in_bus));
	audio_bus_commit(in_view, in_bus);
}

void set_flag(Object *in_view, int in_bus, BusFlag in_flag, bool in_on) {
	const AudioSystem *audio = AudioSystem::get_singleton();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	switch (in_flag) {
		case BusFlag::SOLO: {
			history->create_action(TTR("Toggle Audio Bus Solo"));
			audio_bus_record_value("set_bus_solo", in_bus, in_on, audio->is_bus_solo(in_bus));
		} break;
		case BusFlag::MUTE: {
			history->create_action(TTR("Toggle Audio Bus Mute"));
			audio_bus_record_value("set_bus_mute", in_bus, in_on, audio->is_bus_mute(in_bus));
		} break;
		case BusFlag::BYPASS: {
			history->create_action(TTR("Toggle Audio Bus Bypass Effects"));
			audio_bus_record_value("set_bus_bypass_effects", in_bus, in_on, audio->is_bus_bypassing_effects(in_bus));
		} break;
	}
	audio_bus_commit(in_view, in_bus);
}

void set_send(Object *in_view, int in_bus, const String &in_send) {
	EditorUndoRedoManager::get_singleton()->create_action(TTR("Select Audio Bus Send"));
	audio_bus_record_value("set_bus_send", in_bus, in_send, AudioSystem::get_singleton()->get_bus_send(in_bus));
	audio_bus_commit(in_view, in_bus);
}

void reset_volume(Object *in_view, int in_bus) {
	EditorUndoRedoManager::get_singleton()->create_action(TTR("Reset Bus Volume"));
	audio_bus_record_value("set_bus_volume_db", in_bus, 0.f, AudioSystem::get_singleton()->get_bus_volume_db(in_bus));
	audio_bus_commit(in_view, in_bus);
}

void add_effect(Object *in_view, int in_bus, const Ref<AudioEffect> &in_effect) {
	AudioSystem *audio = AudioSystem::get_singleton();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Add Audio Bus Effect"));
	history->add_do_method(audio, "add_bus_effect", in_bus, in_effect, -1);
	history->add_undo_method(audio, "remove_bus_effect", in_bus, audio->get_bus_effect_count(in_bus));
	audio_bus_commit(in_view, in_bus);
}

void set_effect_enabled(Object *in_view, int in_bus, int in_effect, bool in_enabled) {
	AudioSystem *audio = AudioSystem::get_singleton();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	// The history entry has always been named after the send menu.
	history->create_action(TTR("Select Audio Bus Send"));
	history->add_do_method(audio, "set_bus_effect_enabled", in_bus, in_effect, in_enabled);
	history->add_undo_method(audio, "set_bus_effect_enabled", in_bus, in_effect, audio->is_bus_effect_enabled(in_bus, in_effect));
	audio_bus_commit(in_view, in_bus);
}

void delete_effect(Object *in_view, int in_bus, int in_effect) {
	AudioSystem *audio = AudioSystem::get_singleton();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Delete Bus Effect"));
	history->add_do_method(audio, "remove_bus_effect", in_bus, in_effect);
	history->add_undo_method(audio, "add_bus_effect", in_bus, audio->get_bus_effect(in_bus, in_effect), in_effect);
	history->add_undo_method(audio, "set_bus_effect_enabled", in_bus, in_effect, audio->is_bus_effect_enabled(in_bus, in_effect));
	audio_bus_commit(in_view, in_bus);
}

void move_effect(Object *in_view, const EffectMove &in_move) {
	AudioSystem *audio = AudioSystem::get_singleton();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	const bool same_bus = in_move.from_bus == in_move.to_bus;
	const bool enabled = audio->is_bus_effect_enabled(in_move.from_bus, in_move.effect);
	const Ref<AudioEffect> effect = audio->get_bus_effect(in_move.from_bus, in_move.effect);

	history->create_action(TTR("Move Bus Effect"));
	history->add_do_method(audio, "remove_bus_effect", in_move.from_bus, in_move.effect);
	history->add_do_method(audio, "add_bus_effect", in_move.to_bus, effect, in_move.paste_at);

	// The calls below need the slot the effect ends up in, also when it is appended.
	int slot = in_move.paste_at;
	if (slot == -1) {
		slot = audio->get_bus_effect_count(in_move.to_bus) - (same_bus ? 1 : 0);
	}
	if (!enabled) {
		history->add_do_method(audio, "set_bus_effect_enabled", in_move.to_bus, slot, false);
	}

	history->add_undo_method(audio, "remove_bus_effect", in_move.to_bus, slot);
	history->add_undo_method(audio, "add_bus_effect", in_move.from_bus, effect, in_move.effect);
	if (!enabled) {
		history->add_undo_method(audio, "set_bus_effect_enabled", in_move.from_bus, in_move.effect, false);
	}

	audio_bus_record_redraw(in_view, in_move.to_bus);
	if (!same_bus) {
		audio_bus_record_redraw(in_view, in_move.from_bus);
	}
	history->commit_action();
}

void add_bus() {
	AudioSystem *audio = AudioSystem::get_singleton();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Add Audio Bus"));
	history->add_do_method(audio, "set_bus_count", audio->get_bus_count() + 1);
	history->add_undo_method(audio, "set_bus_count", audio->get_bus_count());
	history->commit_action();
}

void delete_bus(int in_bus) {
	AudioSystem *audio = AudioSystem::get_singleton();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Delete Audio Bus"));
	history->add_do_method(audio, "remove_bus", in_bus);
	history->add_undo_method(audio, "add_bus", in_bus);
	audio_bus_replay_settings(in_bus, in_bus, audio->get_bus_name(in_bus), [&](const char *p_method, const auto &...p_args) {
		history->add_undo_method(audio, p_method, p_args...);
	});
	history->commit_action();
}

void duplicate_bus(Object *in_view, int in_bus) {
	AudioSystem *audio = AudioSystem::get_singleton();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	const int copy = in_bus + 1;
	history->create_action(TTR("Duplicate Audio Bus"));
	history->add_do_method(audio, "add_bus", copy);
	audio_bus_replay_settings(in_bus, copy, audio->get_bus_name(in_bus) + " Copy", [&](const char *p_method, const auto &...p_args) {
		history->add_do_method(audio, p_method, p_args...);
	});
	history->add_do_method(in_view, "_update_bus", copy);
	history->add_undo_method(audio, "remove_bus", copy);
	history->commit_action();
}

void move_bus(int in_bus, int in_to_index) {
	AudioSystem *audio = AudioSystem::get_singleton();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	const audio_bus_rules::BusMove back = audio_bus_rules::reverse_of({ in_bus, in_to_index });
	history->create_action(TTR("Move Audio Bus"));
	history->add_do_method(audio, "move_bus", in_bus, in_to_index);
	history->add_undo_method(audio, "move_bus", back.bus, back.to_index);
	history->commit_action();
}

} // namespace audio_bus_actions

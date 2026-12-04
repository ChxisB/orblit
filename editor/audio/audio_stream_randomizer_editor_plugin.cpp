/**************************************************************************/
/*  audio_stream_randomizer_editor_plugin.cpp                             */

#include "audio_stream_randomizer_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/resources/audio/audio_stream_randomizer.h"

void AudioStreamRandomizerEditorPlugin::edit(Object *in_object) {
}

bool AudioStreamRandomizerEditorPlugin::handles(Object *in_object) const {
	return false;
}

void AudioStreamRandomizerEditorPlugin::make_visible(bool in_visible) {
}

void AudioStreamRandomizerEditorPlugin::_move_stream_array_element(Object *in_undo_redo, Object *in_edited, const String &in_array_prefix, int in_from_index, int in_to_pos) {
	EditorUndoRedoManager *undo_redo_man = Object::cast_to<EditorUndoRedoManager>(in_undo_redo);
	RETURN_IF_NULL(undo_redo_man);

	AudioStreamRandomizer *randomizer = Object::cast_to<AudioStreamRandomizer>(in_edited);
	if (!randomizer) {
		return;
	}

	// Compute the array indices to save.
	int begin = 0;
	int end;
	if (in_array_prefix == "stream_") {
		end = randomizer->get_streams_count();
	} else {
		RETURN_AFTER_ERROR_MSG("Invalid array prefix for AudioStreamRandomizer.");
	}
	if (in_from_index < 0) {
		// Adding new.
		if (in_to_pos >= 0) {
			begin = in_to_pos;
		} else {
			end = 0; // Nothing to save when adding at the end.
		}
	} else if (in_to_pos < 0) {
		// Removing.
		begin = in_from_index;
	} else {
		// Moving.
		begin = MIN(in_from_index, in_to_pos);
		end = MIN(MAX(in_from_index, in_to_pos) + 1, end);
	}

#define ADD_UNDO(obj, property) undo_redo_man->add_undo_property(obj, property, obj->get(property));
	// Save layers' properties.
	if (in_from_index < 0) {
		undo_redo_man->add_undo_method(randomizer, "remove_stream", in_to_pos < 0 ? randomizer->get_streams_count() : in_to_pos);
	} else if (in_to_pos < 0) {
		undo_redo_man->add_undo_method(randomizer, "add_stream", in_from_index, Ref<AudioStream>());
	}

	List<PropertyInfo> properties;
	randomizer->get_property_list(&properties);
	for (PropertyInfo pi : properties) {
		if (pi.name.begins_with(in_array_prefix)) {
			String str = pi.name.trim_prefix(in_array_prefix);
			int to_char_index = 0;
			while (to_char_index < str.length()) {
				if (str[to_char_index] < '0' || str[to_char_index] > '9') {
					break;
				}
				to_char_index++;
			}
			if (to_char_index > 0) {
				int array_index = str.left(to_char_index).to_int();
				if (array_index >= begin && array_index < end) {
					ADD_UNDO(randomizer, pi.name);
				}
			}
		}
	}
#undef ADD_UNDO

	if (in_from_index < 0) {
		undo_redo_man->add_do_method(randomizer, "add_stream", in_to_pos, Ref<AudioStream>());
	} else if (in_to_pos < 0) {
		undo_redo_man->add_do_method(randomizer, "remove_stream", in_from_index);
	} else {
		undo_redo_man->add_do_method(randomizer, "move_stream", in_from_index, in_to_pos);
	}
}

AudioStreamRandomizerEditorPlugin::AudioStreamRandomizerEditorPlugin() {
	EditorNode::get_editor_data().add_move_array_element_function(CACHED_NAME("AudioStreamRandomizer"), member_callable(this, &AudioStreamRandomizerEditorPlugin::_move_stream_array_element));
}

/**************************************************************************/
/*  audio_stream_randomizer_editor_plugin.h                               */

#pragma once

#include "editor/plugins/editor_plugin.h"

class AudioStreamRandomizerEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(AudioStreamRandomizerEditorPlugin, EditorPlugin);

private:
	void _move_stream_array_element(Object *in_undo_redo, Object *in_edited, const String &in_array_prefix, int in_from_index, int in_to_pos);

public:
	virtual String get_plugin_name() const override { return "AudioStreamRandomizer"; }
	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;
	virtual void make_visible(bool in_visible) override;

	AudioStreamRandomizerEditorPlugin();
};

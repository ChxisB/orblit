/**************************************************************************/
/*  interactive_music_register.cpp                                        */

#include "interactive_music_register.h"

#include "audio_stream_interactive.h"
#include "audio_stream_playlist.h"
#include "audio_stream_synchronized.h"

#include "core/object/class_registry.h"

#ifdef TOOLS_ENABLED
#include "editor/audio_stream_interactive_editor_plugin.h"
#endif

void initialize_interactive_music_module(ModuleInitializationLevel in_level) {
	if (in_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		ORBLIT_REGISTER_CLASS(AudioStreamPlaylist);
		ORBLIT_REGISTER_ABSTRACT_CLASS(AudioStreamPlaybackPlaylist);
		ORBLIT_REGISTER_CLASS(AudioStreamInteractive);
		ORBLIT_REGISTER_ABSTRACT_CLASS(AudioStreamPlaybackInteractive);
		ORBLIT_REGISTER_CLASS(AudioStreamSynchronized);
		ORBLIT_REGISTER_ABSTRACT_CLASS(AudioStreamPlaybackSynchronized);
	}
#ifdef TOOLS_ENABLED
	if (in_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		EditorPlugins::add_by_type<AudioStreamInteractiveEditorPlugin>();
	}
#endif
}

void uninitialize_interactive_music_module(ModuleInitializationLevel in_level) {
	// Nothing to do here.
}

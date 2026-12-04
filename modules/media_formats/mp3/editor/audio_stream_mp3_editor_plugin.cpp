/**************************************************************************/
/*  audio_stream_mp3_editor_plugin.cpp                                    */

#include "audio_stream_mp3_editor_plugin.h"

#include "modules/media_formats/mp3/audio_stream_mp3.h"

bool EditorInspectorPluginAudioStreamMP3::can_handle(Object *in_object) {
	return Object::cast_to<AudioStreamMP3>(in_object) != nullptr;
}

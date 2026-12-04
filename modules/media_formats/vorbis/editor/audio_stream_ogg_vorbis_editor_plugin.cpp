/**************************************************************************/
/*  audio_stream_ogg_vorbis_editor_plugin.cpp                             */

#include "audio_stream_ogg_vorbis_editor_plugin.h"

#include "modules/media_formats/vorbis/audio_stream_ogg_vorbis.h"

bool EditorInspectorPluginAudioStreamOggVorbis::can_handle(Object *in_object) {
	return Object::cast_to<AudioStreamOggVorbis>(in_object) != nullptr;
}

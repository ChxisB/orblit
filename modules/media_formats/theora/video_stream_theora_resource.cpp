/**************************************************************************/
/*  video_stream_theora_resource.cpp                                      */

#include "video_stream_theora.h"

#include "core/object/class_registry.h"

Ref<VideoStreamPlayback> VideoStreamTheora::instantiate_playback() {
	Ref<VideoStreamPlaybackTheora> playback;
	playback.instantiate();
	playback->set_audio_track(audio_track);
	playback->set_file(file);
	return playback;
}

Ref<Resource> ResourceFormatLoaderTheora::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	const bool readable = FileAccess::open(in_path, FileAccess::READ).is_valid();
	if (out_error_arg) {
		*out_error_arg = readable ? OK : ERR_CANT_OPEN;
	}
	if (!readable) {
		return Ref<Resource>();
	}

	Ref<VideoStreamTheora> stream;
	stream.instantiate();
	stream->set_file(in_path);
	return stream;
}

void ResourceFormatLoaderTheora::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("ogv");
}

bool ResourceFormatLoaderTheora::handles_type(const String &in_type_arg) const {
	return ClassRegistry::is_parent_class(in_type_arg, "VideoStream");
}

String ResourceFormatLoaderTheora::get_resource_type(const String &in_path) const {
	return in_path.has_extension("ogv") ? "VideoStreamTheora" : "";
}

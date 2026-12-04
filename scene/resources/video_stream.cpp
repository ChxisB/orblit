/**************************************************************************/
/*  video_stream.cpp                                                      */

#include "video_stream.h"

#include "core/object/class_registry.h"

// VideoStreamPlayback starts here.

void VideoStreamPlayback::register_members() {
	ClassRegistry::bind_method(D_METHOD("mix_audio", "num_frames", "buffer", "offset"), &VideoStreamPlayback::mix_audio, DEFVAL(PackedFloat32Array()), DEFVAL(0));
	ORBLIT_VIRTUAL_BIND(_stop);
	ORBLIT_VIRTUAL_BIND(_play);
	ORBLIT_VIRTUAL_BIND(_is_playing);
	ORBLIT_VIRTUAL_BIND(_set_paused, "paused");
	ORBLIT_VIRTUAL_BIND(_is_paused);
	ORBLIT_VIRTUAL_BIND(_get_length);
	ORBLIT_VIRTUAL_BIND(_get_playback_position);
	ORBLIT_VIRTUAL_BIND(_seek, "time");
	ORBLIT_VIRTUAL_BIND(_set_audio_track, "idx");
	ORBLIT_VIRTUAL_BIND(_get_texture);
	ORBLIT_VIRTUAL_BIND(_update, "delta");
	ORBLIT_VIRTUAL_BIND(_get_channels);
	ORBLIT_VIRTUAL_BIND(_get_mix_rate);
}

VideoStreamPlayback::VideoStreamPlayback() {
}

VideoStreamPlayback::~VideoStreamPlayback() {
}

void VideoStreamPlayback::stop() {
	ORBLIT_VIRTUAL_CALL(_stop);
}

void VideoStreamPlayback::play() {
	ORBLIT_VIRTUAL_CALL(_play);
}

bool VideoStreamPlayback::is_playing() const {
	bool ret;
	if (ORBLIT_VIRTUAL_CALL(_is_playing, ret)) {
		return ret;
	}
	return false;
}

void VideoStreamPlayback::set_paused(bool in_paused) {
	ORBLIT_VIRTUAL_CALL(_set_paused, in_paused);
}

bool VideoStreamPlayback::is_paused() const {
	bool ret;
	if (ORBLIT_VIRTUAL_CALL(_is_paused, ret)) {
		return ret;
	}
	return false;
}

double VideoStreamPlayback::get_length() const {
	double ret;
	if (ORBLIT_VIRTUAL_CALL(_get_length, ret)) {
		return ret;
	}
	return 0;
}

double VideoStreamPlayback::get_playback_position() const {
	double ret;
	if (ORBLIT_VIRTUAL_CALL(_get_playback_position, ret)) {
		return ret;
	}
	return 0;
}

void VideoStreamPlayback::seek(double in_time) {
	ORBLIT_VIRTUAL_CALL(_seek, in_time);
}

void VideoStreamPlayback::set_audio_track(int in_idx_arg) {
	ORBLIT_VIRTUAL_CALL(_set_audio_track, in_idx_arg);
}

Ref<Texture2D> VideoStreamPlayback::get_texture() const {
	Ref<Texture2D> ret;
	if (ORBLIT_VIRTUAL_CALL(_get_texture, ret)) {
		return ret;
	}
	return nullptr;
}

void VideoStreamPlayback::update(double in_delta_arg) {
	ORBLIT_VIRTUAL_CALL(_update, in_delta_arg);
}

void VideoStreamPlayback::set_mix_callback(AudioMixCallback in_callback, void *in_userdata) {
	mix_callback = in_callback;
	mix_udata = in_userdata;
}

int VideoStreamPlayback::get_channels() const {
	int ret;
	if (ORBLIT_VIRTUAL_CALL(_get_channels, ret)) {
		_channel_count = ret;
		return ret;
	}
	return 0;
}

int VideoStreamPlayback::get_mix_rate() const {
	int ret;
	if (ORBLIT_VIRTUAL_CALL(_get_mix_rate, ret)) {
		return ret;
	}
	return 0;
}

int VideoStreamPlayback::mix_audio(int num_frames, PackedFloat32Array buffer, int offset) {
	if (num_frames <= 0) {
		return 0;
	}
	if (!mix_callback) {
		return -1;
	}
	RETURN_VALUE_IF_BAD_INDEX(offset, buffer.size(), -1);
	RETURN_VALUE_IF_BAD_INDEX((_channel_count < 1 ? 1 : _channel_count) * num_frames - 1, buffer.size() - offset, -1);
	return mix_callback(mix_udata, buffer.ptr() + offset, num_frames);
}

/* --- NOTE VideoStream starts here. ----- */

Ref<VideoStreamPlayback> VideoStream::instantiate_playback() {
	Ref<VideoStreamPlayback> ret;
	if (ORBLIT_VIRTUAL_CALL(_instantiate_playback, ret)) {
		RETURN_VALUE_IF_MSG(ret.is_null(), nullptr, "Plugin returned null playback");
		ret->set_audio_track(audio_track);
		return ret;
	}
	return nullptr;
}

void VideoStream::set_file(const String &in_file) {
	file = in_file;
	emit_changed();
}

String VideoStream::get_file() {
	return file;
}

void VideoStream::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_file", "file"), &VideoStream::set_file);
	ClassRegistry::bind_method(D_METHOD("get_file"), &VideoStream::get_file);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "file"), "set_file", "get_file");

	ORBLIT_VIRTUAL_BIND(_instantiate_playback);
}

VideoStream::VideoStream() {
}

VideoStream::~VideoStream() {
}

void VideoStream::set_audio_track(int in_track) {
	audio_track = in_track;
}

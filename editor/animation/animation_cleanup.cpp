/**************************************************************************/
/*  animation_cleanup.cpp                                                 */

#include "animation_cleanup.h"

#include "scene/resources/audio/audio_stream.h"

namespace AnimationCleanup {

namespace {

// True when the key at `in_key` is the last one, or the next key lies past `in_limit`.
bool is_last_key_before(const Animation &in_anim, int in_track, int in_key, double in_limit) {
	const int count = in_anim.track_get_key_count(in_track);
	return in_key == count - 1 || (in_key + 1 < count && in_anim.track_get_key_time(in_track, in_key + 1) > in_limit);
}

void remove_keys_where(Animation &in_anim, int in_track, bool (*in_is_outside)(double, double)) {
	for (int key = 0; key < in_anim.track_get_key_count(in_track); key++) {
		if (in_is_outside(in_anim.track_get_key_time(in_track, key), in_anim.get_length())) {
			in_anim.track_remove_key(in_track, key);
			key--;
		}
	}
}

bool is_before_start(double in_time, double) {
	return in_time < 0;
}

bool is_past_end(double in_time, double in_length) {
	return in_time > in_length;
}

void trim_audio_head(Animation &in_anim, int in_track) {
	for (int key = 0; key < in_anim.track_get_key_count(in_track); key++) {
		const double time = in_anim.track_get_key_time(in_track, key);
		if (time >= 0) {
			continue;
		}
		if (!is_last_key_before(in_anim, in_track, key, 0)) {
			in_anim.track_remove_key(in_track, key);
			key--;
			continue;
		}

		const Ref<AudioStream> stream = in_anim.audio_track_get_key_stream(in_track, key);
		if (stream.is_null()) {
			continue;
		}
		const double playable = stream->get_length() - in_anim.audio_track_get_key_end_offset(in_track, key);
		const double start_offset = in_anim.audio_track_get_key_start_offset(in_track, key) - time;
		if (start_offset >= playable) {
			in_anim.track_remove_key(in_track, key);
			key--;
			continue;
		}
		in_anim.audio_track_set_key_start_offset(in_track, key, start_offset);
		in_anim.track_set_key_time(in_track, key, 0);
	}
}

void trim_audio_tail(Animation &in_anim, int in_track) {
	const double length = in_anim.get_length();
	for (int key = 0; key < in_anim.track_get_key_count(in_track); key++) {
		const double time = in_anim.track_get_key_time(in_track, key);
		if (time > length) {
			in_anim.track_remove_key(in_track, key);
			key--;
			continue;
		}
		if (!is_last_key_before(in_anim, in_track, key, length)) {
			continue;
		}

		const Ref<AudioStream> stream = in_anim.audio_track_get_key_stream(in_track, key);
		if (stream.is_null()) {
			continue;
		}
		const double playable = stream->get_length() - in_anim.audio_track_get_key_start_offset(in_track, key);
		// A stream that ends inside the animation needs no end offset.
		if (time + playable < length) {
			continue;
		}
		const double end_offset = time + playable - length;
		if (end_offset >= playable) {
			in_anim.track_remove_key(in_track, key);
			key--;
			continue;
		}
		in_anim.audio_track_set_key_end_offset(in_track, key, end_offset);
	}
}

} //namespace

void trim_before_start(Animation &in_anim, int in_track) {
	// A key that already sits at zero must not be replaced by a moved audio key.
	const bool moves_audio = in_anim.track_get_type(in_track) == Animation::TYPE_AUDIO && in_anim.track_find_key(in_track, 0, Animation::FIND_MODE_EXACT) < 0;
	if (moves_audio) {
		trim_audio_head(in_anim, in_track);
	} else {
		remove_keys_where(in_anim, in_track, is_before_start);
	}
}

void trim_past_end(Animation &in_anim, int in_track) {
	if (in_anim.track_get_type(in_track) == Animation::TYPE_AUDIO) {
		trim_audio_tail(in_anim, in_track);
	} else {
		remove_keys_where(in_anim, in_track, is_past_end);
	}
}

void remove_unconvertible_keys(Animation &in_anim, int in_track, Variant::Type in_property_type) {
	for (int key = 0; key < in_anim.track_get_key_count(in_track); key++) {
		if (!Variant::can_convert(in_anim.track_get_key_value(in_track, key).get_type(), in_property_type)) {
			in_anim.track_remove_key(in_track, key);
			key--;
		}
	}
}

} //namespace AnimationCleanup

/**************************************************************************/
/*  audio_stream_player_internal.h                                        */

#pragma once

#include "core/containers/safe_refcount.h"
#include "core/object/ref_counted.h"
#include "systems/audio/audio_system_enums.h"

class AudioStream;
class AudioStreamPlayback;
class AudioSamplePlayback;
class Entity;

class AudioStreamPlayerInternal : public Object {
	ORBLIT_CLASS(AudioStreamPlayerInternal, Object);

private:
	struct ParameterData {
		StringName path;
		Variant value;
	};

	static inline const String PARAM_PREFIX = "parameters/";

	Entity *node = nullptr;
	Callable play_callable;
	Callable stop_callable;
	bool physical = false;
	AuSE::PlaybackType playback_type = AuSE::PlaybackType::PLAYBACK_TYPE_DEFAULT;

	HashMap<StringName, ParameterData> playback_parameters;

	void _set_process(bool in_enabled);
	void _update_stream_parameters();

	bool _is_sample();

public:
	Vector<Ref<AudioStreamPlayback>> stream_playbacks;
	Ref<AudioStream> stream;

	SafeFlag active;

	float pitch_scale = 1.0;
	float volume_db = 0.0;
	bool autoplay = false;
	StringName bus;
	int max_polyphony = 1;

	void process();
	void ensure_playback_limit();

	void notification(int in_what);
	bool set(const StringName &in_name_arg, const Variant &in_value);
	bool get(const StringName &in_name_arg, Variant &out_ret) const;
	void get_property_list(List<PropertyInfo> *in_list_arg) const;

	void set_stream(Ref<AudioStream> in_stream);
	void set_pitch_scale(float in_pitch_scale);
	void set_max_polyphony(int in_max_polyphony);

	StringName get_bus() const;

	Ref<AudioStreamPlayback> play_basic();
	void seek(float in_seconds);
	void stop_basic();
	bool is_playing() const;
	float get_playback_position();

	void set_playing(bool in_enable);
	bool is_active() const;

	void set_stream_paused(bool in_pause);
	bool get_stream_paused() const;

	bool has_stream_playback();
	Ref<AudioStreamPlayback> get_stream_playback();

	void set_playback_type(AuSE::PlaybackType in_playback_type);
	AuSE::PlaybackType get_playback_type() const;

	AudioStreamPlayerInternal(Entity *in_node_arg, const Callable &in_play_callable, const Callable &in_stop_callable, bool in_physical);
};

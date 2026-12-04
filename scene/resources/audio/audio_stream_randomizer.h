/**************************************************************************/
/*  audio_stream_randomizer.h                                             */

#pragma once

#include "scene/property_list_helper.h"
#include "scene/resources/audio/audio_stream.h"

class AudioStreamPlaybackRandomizer;

class AudioStreamRandomizer : public AudioStream {
	ORBLIT_CLASS(AudioStreamRandomizer, AudioStream);

public:
	enum PlaybackMode {
		PLAYBACK_RANDOM_NO_REPEATS,
		PLAYBACK_RANDOM,
		PLAYBACK_SEQUENTIAL,
	};

private:
	friend class AudioStreamPlaybackRandomizer;

	struct PoolEntry {
		Ref<AudioStream> stream;
		float weight = 1.0;
	};

	static inline PropertyListHelper base_property_helper;
	PropertyListHelper property_helper;

	HashSet<AudioStreamPlaybackRandomizer *> playbacks;
	Vector<PoolEntry> audio_stream_pool;
	float random_pitch_scale = 1.0f;
	float random_volume_offset_db = 0.0f;

	Ref<AudioStreamPlayback> instance_playback_random();
	Ref<AudioStreamPlayback> instance_playback_no_repeats();
	Ref<AudioStreamPlayback> instance_playback_sequential();

	Ref<AudioStream> last_playback = nullptr;
	PlaybackMode playback_mode = PLAYBACK_RANDOM_NO_REPEATS;

protected:
	static void register_members();

	bool _set(const StringName &in_name_arg, const Variant &in_value) { return property_helper.property_set_value(in_name_arg, in_value); }
	bool _get(const StringName &in_name_arg, Variant &out_ret) const { return property_helper.property_get_value(in_name_arg, out_ret); }
	void _get_property_list(List<PropertyInfo> *in_list_arg) const { property_helper.get_property_list(in_list_arg); }
	bool _property_can_revert(const StringName &in_name_arg) const { return property_helper.property_can_revert(in_name_arg); }
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const { return property_helper.property_get_revert(in_name_arg, out_property); }

public:
	void add_stream(int in_index, Ref<AudioStream> in_stream, float in_weight = 1.0);
	void move_stream(int in_index_from, int in_index_to);
	void remove_stream(int in_index);

	void set_stream(int in_index, Ref<AudioStream> in_stream);
	Ref<AudioStream> get_stream(int in_index) const;
	void set_stream_probability_weight(int in_index, float in_weight);
	float get_stream_probability_weight(int in_index) const;

	void set_streams_count(int in_count);
	int get_streams_count() const;

	void set_random_pitch_semitones(float in_pitch_semitones);
	float get_random_pitch_semitones() const;

	void set_random_pitch(float in_pitch_scale);
	float get_random_pitch() const;

	void set_random_volume_offset_db(float in_volume_offset_db);
	float get_random_volume_offset_db() const;

	void set_playback_mode(PlaybackMode in_playback_mode);
	PlaybackMode get_playback_mode() const;

	virtual Ref<AudioStreamPlayback> instantiate_playback() override;

	virtual double get_length() const override; //if supported, otherwise return 0
	virtual bool is_monophonic() const override;

	virtual bool is_meta_stream() const override { return true; }

	AudioStreamRandomizer();
};

class AudioStreamPlaybackRandomizer : public AudioStreamPlayback {
	ORBLIT_CLASS(AudioStreamPlaybackRandomizer, AudioStreamPlayback);
	friend class AudioStreamRandomizer;

	Ref<AudioStreamRandomizer> randomizer;
	Ref<AudioStreamPlayback> playback;
	Ref<AudioStreamPlayback> playing;

	float pitch_scale;
	float volume_scale;

public:
	virtual void start(double in_from_pos = 0.0) override;
	virtual void stop() override;
	virtual bool is_playing() const override;

	virtual int get_loop_count() const override; //times it looped

	virtual double get_playback_position() const override;
	virtual void seek(double in_time) override;

	virtual int mix(AudioFrame *in_buffer_arg, float in_rate_scale, int in_frames) override;

	virtual void tag_used_streams() override;

	~AudioStreamPlaybackRandomizer();
};

DECLARE_VARIANT_ENUM(AudioStreamRandomizer::PlaybackMode);

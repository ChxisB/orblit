/**************************************************************************/
/*  audio_stream_polyphonic.h                                             */

#pragma once

#include "core/containers/local_vector.h"
#include "scene/resources/audio/audio_stream.h"
#include "scene/scene_string_names.h"
#include "systems/audio/audio_system_enums.h"

class AudioStreamPolyphonic : public AudioStream {
	ORBLIT_CLASS(AudioStreamPolyphonic, AudioStream)
	int polyphony = 32;

	AuSE::PlaybackType playback_type;

	static void register_members();

public:
	virtual Ref<AudioStreamPlayback> instantiate_playback() override;
	virtual bool is_monophonic() const override;

	void set_polyphony(int in_voices);
	int get_polyphony() const;

	virtual bool is_meta_stream() const override { return true; }

	AudioStreamPolyphonic();
};

class AudioStreamPlaybackPolyphonic : public AudioStreamPlayback {
	ORBLIT_CLASS(AudioStreamPlaybackPolyphonic, AudioStreamPlayback)

	constexpr static uint32_t INTERNAL_BUFFER_LEN = 128;

	struct Stream {
		SafeFlag active;
		SafeFlag pending_play;
		SafeFlag finish_request;
		float play_offset = 0;
		float pitch_scale = 1.0;
		Ref<AudioStream> stream;
		Ref<AudioStreamPlayback> stream_playback;
		float prev_volume_db = 0;
		float volume_db = 0;
		uint32_t id = 0;

		Stream() :
				active(false), pending_play(false), finish_request(false) {}
	};

	LocalVector<Stream> streams;
	AudioFrame internal_buffer[INTERNAL_BUFFER_LEN];

	bool active = false;
	uint32_t id_counter = 1;

	bool _is_sample = false;
	Ref<AudioSamplePlayback> sample_playback;

	_FORCE_INLINE_ Stream *_find_stream(int64_t in_id_arg);
	_FORCE_INLINE_ const Stream *_find_stream(int64_t in_id_arg) const;

	friend class AudioStreamPolyphonic;

protected:
	static void register_members();

public:
	typedef int64_t ID;
	enum {
		INVALID_ID = -1
	};

	virtual void start(double in_from_pos = 0.0) override;
	virtual void stop() override;
	virtual bool is_playing() const override;

	virtual int get_loop_count() const override; //times it looped

	virtual double get_playback_position() const override;
	virtual void seek(double in_time) override;

	virtual void tag_used_streams() override;

	virtual int mix(AudioFrame *in_buffer_arg, float in_rate_scale, int in_frames) override;

	ID play_stream(const Ref<AudioStream> &in_stream, float in_from_offset = 0, float in_volume_db = 0, float in_pitch_scale = 1.0, AuSE::PlaybackType in_playback_type = AuSE::PlaybackType::PLAYBACK_TYPE_DEFAULT, const StringName &in_bus = SCENE_NAME(Master));
	void set_stream_volume(ID in_stream_id, float in_volume_db);
	void set_stream_pitch_scale(ID in_stream_id, float in_pitch_scale);
	bool is_stream_playing(ID in_stream_id) const;
	void stop_stream(ID in_stream_id);

	virtual void set_is_sample(bool in_is_sample) override;
	virtual bool get_is_sample() const override;
	virtual Ref<AudioSamplePlayback> get_sample_playback() const override;
	virtual void set_sample_playback(const Ref<AudioSamplePlayback> &in_playback) override;

private:
public:
	AudioStreamPlaybackPolyphonic();
};

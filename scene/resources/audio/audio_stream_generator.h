/**************************************************************************/
/*  audio_stream_generator.h                                              */

#pragma once

#include "core/containers/ring_buffer.h"
#include "scene/resources/audio/audio_stream.h"

class AudioStreamGenerator : public AudioStream {
	ORBLIT_CLASS(AudioStreamGenerator, AudioStream);

public:
	enum AudioStreamGeneratorMixRate {
		MIX_RATE_OUTPUT,
		MIX_RATE_INPUT,
		MIX_RATE_CUSTOM,
		MIX_RATE_MAX,
	};

private:
	AudioStreamGeneratorMixRate mix_rate_mode = MIX_RATE_CUSTOM;
	float mix_rate = 44100;
	float buffer_len = 0.5;

protected:
	static void register_members();

public:
	float _get_target_rate() const;

	void set_mix_rate(float in_mix_rate);
	float get_mix_rate() const;

	void set_mix_rate_mode(AudioStreamGeneratorMixRate in_mix_rate_mode);
	AudioStreamGeneratorMixRate get_mix_rate_mode() const;

	void set_buffer_length(float in_seconds);
	float get_buffer_length() const;

	virtual Ref<AudioStreamPlayback> instantiate_playback() override;

	virtual double get_length() const override;
	virtual bool is_monophonic() const override;
	AudioStreamGenerator() {}
};

class AudioStreamGeneratorPlayback : public AudioStreamPlaybackResampled {
	ORBLIT_CLASS(AudioStreamGeneratorPlayback, AudioStreamPlaybackResampled);
	friend class AudioStreamGenerator;
	RingBuffer<AudioFrame> buffer;
	int skips;
	bool active;
	float mixed;
	Ref<AudioStreamGenerator> generator;

protected:
	virtual int _mix_internal(AudioFrame *in_buffer_arg, int in_frames) override;
	virtual float get_stream_sampling_rate() override;

	static void register_members();

public:
	virtual void start(double in_from_pos = 0.0) override;
	virtual void stop() override;
	virtual bool is_playing() const override;

	virtual int get_loop_count() const override; //times it looped

	virtual double get_playback_position() const override;
	virtual void seek(double in_time) override;

	bool push_frame(const Vector2 &in_frame_arg);
	bool can_push_buffer(int in_frames) const;
	bool push_buffer(const PackedVector2Array &in_frames);
	int get_frames_available() const;
	int get_skips() const;

	virtual void tag_used_streams() override;

	void clear_buffer();

	AudioStreamGeneratorPlayback();
};

DECLARE_VARIANT_ENUM(AudioStreamGenerator::AudioStreamGeneratorMixRate);

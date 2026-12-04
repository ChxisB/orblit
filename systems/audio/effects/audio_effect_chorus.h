/**************************************************************************/
/*  audio_effect_chorus.h                                                 */

#pragma once

#include "systems/audio/audio_effect.h"

class AudioEffectChorus;

class AudioEffectChorusInstance : public AudioEffectInstance {
	ORBLIT_CLASS(AudioEffectChorusInstance, AudioEffectInstance);
	friend class AudioEffectChorus;
	Ref<AudioEffectChorus> base;

	Vector<AudioFrame> audio_buffer;
	unsigned int buffer_pos;
	unsigned int buffer_mask;

	AudioFrame filter_h[4];
	uint64_t cycles[4];

	void _process_chunk(const AudioFrame *in_src_frames, AudioFrame *in_dst_frames, int in_frame_count_arg);

public:
	virtual void process(const AudioFrame *in_src_frames, AudioFrame *in_dst_frames, int in_frame_count_arg) override;
};

class AudioEffectChorus : public AudioEffect {
	ORBLIT_CLASS(AudioEffectChorus, AudioEffect);

	friend class AudioEffectChorusInstance;

public:
	static constexpr int32_t MAX_DELAY_MS = 50;
	static constexpr int32_t MAX_DEPTH_MS = 20;
	static constexpr int32_t MAX_WIDTH_MS = 50;
	static constexpr int32_t MAX_VOICES = 4;
	static constexpr int32_t CYCLES_FRAC = 16;
	static constexpr int32_t CYCLES_MASK = (1 << CYCLES_FRAC) - 1;
	static constexpr int32_t MAX_CHANNELS = 4;
	static constexpr int32_t MS_CUTOFF_MAX = 16000;

private:
	struct Voice {
		float delay;
		float rate;
		float depth;
		float level;
		float cutoff;
		float pan;

		Voice() {
			delay = 12.0;
			rate = 1;
			depth = 0;
			level = 0;
			cutoff = MS_CUTOFF_MAX;
			pan = 0;
		}

	} voice[MAX_VOICES];

	int voice_count;

	float wet;
	float dry;

protected:
	void _validate_property(PropertyInfo &in_property) const;

	static void register_members();

public:
	void set_voice_count(int in_voices);
	int get_voice_count() const;

	void set_voice_delay_ms(int in_voice, float in_delay_ms);
	float get_voice_delay_ms(int in_voice) const;

	void set_voice_rate_hz(int in_voice, float in_rate_hz);
	float get_voice_rate_hz(int in_voice) const;

	void set_voice_depth_ms(int in_voice, float in_depth_ms);
	float get_voice_depth_ms(int in_voice) const;

	void set_voice_level_db(int in_voice, float in_level_db);
	float get_voice_level_db(int in_voice) const;

	void set_voice_cutoff_hz(int in_voice, float in_cutoff_hz);
	float get_voice_cutoff_hz(int in_voice) const;

	void set_voice_pan(int in_voice, float in_pan);
	float get_voice_pan(int in_voice) const;

	void set_wet(float amount);
	float get_wet() const;

	void set_dry(float amount);
	float get_dry() const;

	Ref<AudioEffectInstance> instantiate() override;

	AudioEffectChorus();
};

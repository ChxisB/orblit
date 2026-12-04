/**************************************************************************/
/*  audio_effect_compressor.h                                             */

#pragma once

#include "systems/audio/audio_effect.h"

class AudioEffectCompressor;

class AudioEffectCompressorInstance : public AudioEffectInstance {
	ORBLIT_CLASS(AudioEffectCompressorInstance, AudioEffectInstance);
	friend class AudioEffectCompressor;
	Ref<AudioEffectCompressor> base;

	float rundb, averatio, runratio, runmax, maxover, gr_meter;
	int current_channel;

public:
	void set_current_channel(int in_channel) { current_channel = in_channel; }
	virtual void process(const AudioFrame *in_src_frames, AudioFrame *in_dst_frames, int in_frame_count_arg) override;
};

class AudioEffectCompressor : public AudioEffect {
	ORBLIT_CLASS(AudioEffectCompressor, AudioEffect);

	friend class AudioEffectCompressorInstance;
	float threshold;
	float ratio;
	float gain;
	float attack_us;
	float release_ms;
	float mix;
	StringName sidechain;

protected:
	static void register_members();

public:
	Ref<AudioEffectInstance> instantiate() override;

	void set_threshold(float in_threshold);
	float get_threshold() const;

	void set_ratio(float in_ratio);
	float get_ratio() const;

	void set_gain(float in_gain);
	float get_gain() const;

	void set_attack_us(float in_attack_us);
	float get_attack_us() const;

	void set_release_ms(float in_release_ms);
	float get_release_ms() const;

	void set_mix(float in_mix);
	float get_mix() const;

	void set_sidechain(const StringName &in_sidechain);
	StringName get_sidechain() const;

	AudioEffectCompressor();
};

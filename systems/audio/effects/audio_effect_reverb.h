/**************************************************************************/
/*  audio_effect_reverb.h                                                 */

#pragma once

#include "systems/audio/audio_effect.h"
#include "systems/audio/effects/reverb_filter.h"

class AudioEffectReverb;

class AudioEffectReverbInstance : public AudioEffectInstance {
	ORBLIT_CLASS(AudioEffectReverbInstance, AudioEffectInstance);

	Ref<AudioEffectReverb> base;

	float tmp_src[Reverb::INPUT_BUFFER_MAX_SIZE];
	float tmp_dst[Reverb::INPUT_BUFFER_MAX_SIZE];

	friend class AudioEffectReverb;

	Reverb reverb[2];

public:
	virtual void process(const AudioFrame *in_src_frames, AudioFrame *in_dst_frames, int in_frame_count_arg) override;
	AudioEffectReverbInstance();
};

class AudioEffectReverb : public AudioEffect {
	ORBLIT_CLASS(AudioEffectReverb, AudioEffect);

	friend class AudioEffectReverbInstance;

	float predelay;
	float predelay_fb;
	float hpf;
	float room_size;
	float damping;
	float spread;
	float dry;
	float wet;

protected:
	static void register_members();

public:
	void set_predelay_msec(float in_msec);
	void set_predelay_feedback(float in_feedback);
	void set_room_size(float in_size_arg);
	void set_damping(float in_damping);
	void set_spread(float in_spread);
	void set_dry(float in_dry);
	void set_wet(float in_wet);
	void set_hpf(float in_hpf);

	float get_predelay_msec() const;
	float get_predelay_feedback() const;
	float get_room_size() const;
	float get_damping() const;
	float get_spread() const;
	float get_dry() const;
	float get_wet() const;
	float get_hpf() const;

	Ref<AudioEffectInstance> instantiate() override;

	AudioEffectReverb();
};

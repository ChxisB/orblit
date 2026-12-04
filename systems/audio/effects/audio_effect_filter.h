/**************************************************************************/
/*  audio_effect_filter.h                                                 */

#pragma once

#include "systems/audio/audio_effect.h"
#include "systems/audio/audio_filter_sw.h"

class AudioEffectFilter;

class AudioEffectFilterInstance : public AudioEffectInstance {
	ORBLIT_CLASS(AudioEffectFilterInstance, AudioEffectInstance);
	friend class AudioEffectFilter;

	Ref<AudioEffectFilter> base;

	AudioFilterSW filter;
	AudioFilterSW::Processor filter_process[2][4];

	template <int S>
	void _process_filter(const AudioFrame *in_src_frames, AudioFrame *in_dst_frames, int in_frame_count_arg);

public:
	virtual void process(const AudioFrame *in_src_frames, AudioFrame *in_dst_frames, int in_frame_count_arg) override;

	AudioEffectFilterInstance();
};

class AudioEffectFilter : public AudioEffect {
	ORBLIT_CLASS(AudioEffectFilter, AudioEffect);

public:
	enum FilterDB {
		FILTER_6DB,
		FILTER_12DB,
		FILTER_18DB,
		FILTER_24DB,
	};
	friend class AudioEffectFilterInstance;

	AudioFilterSW::Mode mode;
	float cutoff;
	float resonance;
	float gain;
	FilterDB db;

protected:
	static void register_members();

public:
	void set_cutoff(float in_freq);
	float get_cutoff() const;

	void set_resonance(float in_amount);
	float get_resonance() const;

	void set_gain(float in_amount);
	float get_gain() const;

	void set_db(FilterDB in_db);
	FilterDB get_db() const;

	Ref<AudioEffectInstance> instantiate() override;

	AudioEffectFilter(AudioFilterSW::Mode in_mode = AudioFilterSW::LOWPASS);
};

DECLARE_VARIANT_ENUM(AudioEffectFilter::FilterDB)

class AudioEffectLowPassFilter : public AudioEffectFilter {
	ORBLIT_CLASS(AudioEffectLowPassFilter, AudioEffectFilter);

	void _validate_property(PropertyInfo &in_property) const {
		if (in_property.name == "gain") {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	}

public:
	AudioEffectLowPassFilter() :
			AudioEffectFilter(AudioFilterSW::LOWPASS) {}
};

class AudioEffectHighPassFilter : public AudioEffectFilter {
	ORBLIT_CLASS(AudioEffectHighPassFilter, AudioEffectFilter);
	void _validate_property(PropertyInfo &in_property) const {
		if (in_property.name == "gain") {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	}

public:
	AudioEffectHighPassFilter() :
			AudioEffectFilter(AudioFilterSW::HIGHPASS) {}
};

class AudioEffectBandPassFilter : public AudioEffectFilter {
	ORBLIT_CLASS(AudioEffectBandPassFilter, AudioEffectFilter);
	void _validate_property(PropertyInfo &in_property) const {
		if (in_property.name == "gain") {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	}

public:
	AudioEffectBandPassFilter() :
			AudioEffectFilter(AudioFilterSW::BANDPASS) {}
};

class AudioEffectNotchFilter : public AudioEffectFilter {
	ORBLIT_CLASS(AudioEffectNotchFilter, AudioEffectFilter);

protected:
	void _validate_property(PropertyInfo &in_property) const {
		if (in_property.name == "gain") {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	}

public:
	AudioEffectNotchFilter() :
			AudioEffectFilter(AudioFilterSW::NOTCH) {}
};

class AudioEffectBandLimitFilter : public AudioEffectFilter {
	ORBLIT_CLASS(AudioEffectBandLimitFilter, AudioEffectFilter);

protected:
	void _validate_property(PropertyInfo &in_property) const {
		if (in_property.name == "gain") {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	}

public:
	AudioEffectBandLimitFilter() :
			AudioEffectFilter(AudioFilterSW::BANDLIMIT) {}
};

class AudioEffectLowShelfFilter : public AudioEffectFilter {
	ORBLIT_CLASS(AudioEffectLowShelfFilter, AudioEffectFilter);

public:
	AudioEffectLowShelfFilter() :
			AudioEffectFilter(AudioFilterSW::LOWSHELF) {}
};

class AudioEffectHighShelfFilter : public AudioEffectFilter {
	ORBLIT_CLASS(AudioEffectHighShelfFilter, AudioEffectFilter);

public:
	AudioEffectHighShelfFilter() :
			AudioEffectFilter(AudioFilterSW::HIGHSHELF) {}
};

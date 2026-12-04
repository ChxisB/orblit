/**************************************************************************/
/*  audio_effect_filter.cpp                                               */

#include "audio_effect_filter.h"

#include "core/object/class_registry.h"
#include "systems/audio/audio_system.h"

template <int S>
void AudioEffectFilterInstance::_process_filter(const AudioFrame *in_src_frames, AudioFrame *in_dst_frames, int in_frame_count_arg) {
	for (int i = 0; i < in_frame_count_arg; i++) {
		float f = in_src_frames[i].left;
		filter_process[0][0].process_one(f);
		if constexpr (S > 1) {
			filter_process[0][1].process_one(f);
		}
		if constexpr (S > 2) {
			filter_process[0][2].process_one(f);
		}
		if constexpr (S > 3) {
			filter_process[0][3].process_one(f);
		}

		in_dst_frames[i].left = f;
	}

	for (int i = 0; i < in_frame_count_arg; i++) {
		float f = in_src_frames[i].right;
		filter_process[1][0].process_one(f);
		if constexpr (S > 1) {
			filter_process[1][1].process_one(f);
		}
		if constexpr (S > 2) {
			filter_process[1][2].process_one(f);
		}
		if constexpr (S > 3) {
			filter_process[1][3].process_one(f);
		}

		in_dst_frames[i].right = f;
	}
}

void AudioEffectFilterInstance::process(const AudioFrame *in_src_frames, AudioFrame *in_dst_frames, int in_frame_count_arg) {
	filter.set_cutoff(base->cutoff);
	filter.set_gain(base->gain);
	filter.set_resonance(base->resonance);
	filter.set_mode(base->mode);
	int stages = int(base->db) + 1;
	filter.set_stages(stages);
	filter.set_sampling_rate(AudioSystem::get_singleton()->get_mix_rate());

	for (int i = 0; i < 2; i++) {
		for (int j = 0; j < 4; j++) {
			filter_process[i][j].update_coeffs();
		}
	}

	if (stages == 1) {
		_process_filter<1>(in_src_frames, in_dst_frames, in_frame_count_arg);
	} else if (stages == 2) {
		_process_filter<2>(in_src_frames, in_dst_frames, in_frame_count_arg);
	} else if (stages == 3) {
		_process_filter<3>(in_src_frames, in_dst_frames, in_frame_count_arg);
	} else if (stages == 4) {
		_process_filter<4>(in_src_frames, in_dst_frames, in_frame_count_arg);
	}
}

AudioEffectFilterInstance::AudioEffectFilterInstance() {
	for (int i = 0; i < 2; i++) {
		for (int j = 0; j < 4; j++) {
			filter_process[i][j].set_filter(&filter);
		}
	}
}

Ref<AudioEffectInstance> AudioEffectFilter::instantiate() {
	Ref<AudioEffectFilterInstance> ins;
	ins.instantiate();
	ins->base = Ref<AudioEffectFilter>(this);

	return ins;
}

void AudioEffectFilter::set_cutoff(float in_freq) {
	cutoff = MAX(in_freq, 1.0);
}

float AudioEffectFilter::get_cutoff() const {
	return cutoff;
}

void AudioEffectFilter::set_resonance(float in_amount) {
	resonance = in_amount;
}

float AudioEffectFilter::get_resonance() const {
	return resonance;
}

void AudioEffectFilter::set_gain(float in_amount) {
	gain = in_amount;
}

float AudioEffectFilter::get_gain() const {
	return gain;
}

void AudioEffectFilter::set_db(FilterDB in_db) {
	db = in_db;
}

AudioEffectFilter::FilterDB AudioEffectFilter::get_db() const {
	return db;
}

void AudioEffectFilter::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_cutoff", "freq"), &AudioEffectFilter::set_cutoff);
	ClassRegistry::bind_method(D_METHOD("get_cutoff"), &AudioEffectFilter::get_cutoff);

	ClassRegistry::bind_method(D_METHOD("set_resonance", "amount"), &AudioEffectFilter::set_resonance);
	ClassRegistry::bind_method(D_METHOD("get_resonance"), &AudioEffectFilter::get_resonance);

	ClassRegistry::bind_method(D_METHOD("set_gain", "amount"), &AudioEffectFilter::set_gain);
	ClassRegistry::bind_method(D_METHOD("get_gain"), &AudioEffectFilter::get_gain);

	ClassRegistry::bind_method(D_METHOD("set_db", "amount"), &AudioEffectFilter::set_db);
	ClassRegistry::bind_method(D_METHOD("get_db"), &AudioEffectFilter::get_db);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cutoff_hz", PROPERTY_HINT_RANGE, "20,20500,1,or_less,exp,suffix:Hz"), "set_cutoff", "get_cutoff");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "resonance", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_resonance", "get_resonance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "gain", PROPERTY_HINT_RANGE, "0,4,0.01"), "set_gain", "get_gain");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "db", PROPERTY_HINT_ENUM, "6 dB,12 dB,18 dB,24 dB"), "set_db", "get_db");

	BIND_ENUM_VALUE(FILTER_6DB);
	BIND_ENUM_VALUE(FILTER_12DB);
	BIND_ENUM_VALUE(FILTER_18DB);
	BIND_ENUM_VALUE(FILTER_24DB);
}

AudioEffectFilter::AudioEffectFilter(AudioFilterSW::Mode in_mode) {
	mode = in_mode;
	cutoff = 2000;
	resonance = 0.5;
	gain = 1.0;
	db = FILTER_6DB;
}

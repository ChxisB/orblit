/**************************************************************************/
/*  audio_filter_sw.h                                                     */

#pragma once

#include "core/typedefs.h"

class AudioFilterSW {
public:
	struct Coeffs {
		double a1 = 0.0;
		double a2 = 0.0;
		double b0 = 0.0;
		double b1 = 0.0;
		double b2 = 0.0;
	};

	enum Mode {
		BANDPASS,
		HIGHPASS,
		LOWPASS,
		NOTCH,
		PEAK,
		BANDLIMIT,
		LOWSHELF,
		HIGHSHELF
	};

	class Processor { // Simple filter processor.
		AudioFilterSW *filter = nullptr;
		Coeffs coeffs;
		// History.
		float ha1 = 0.0f;
		float ha2 = 0.0f;
		float hb1 = 0.0f;
		float hb2 = 0.0f;
		Coeffs incr_coeffs;

	public:
		void set_filter(AudioFilterSW *in_filter, bool in_clear_history = true);
		void process(float *in_samples_arg, int in_amount, int in_stride_arg = 1, bool in_interpolate = false);
		void update_coeffs(int in_interp_buffer_len = 0);
		_ALWAYS_INLINE_ void process_one(float &in_sample);
		_ALWAYS_INLINE_ void process_one_interp(float &in_sample);

		Processor();
	};

private:
	float cutoff = 5000.0f;
	float resonance = 0.5f;
	float gain = 1.0f;
	float sampling_rate = 44100.0f;
	int stages = 1;
	Mode mode = LOWPASS;

public:
	float get_response(float in_freq, Coeffs *in_coeffs);

	void set_mode(Mode in_mode);
	void set_cutoff(float in_cutoff);
	void set_resonance(float in_resonance);
	void set_gain(float in_gain);
	void set_sampling_rate(float in_srate);
	void set_stages(int in_stages); //adjust for multiple stages

	void prepare_coefficients(Coeffs *in_coeffs);

	AudioFilterSW() {}
};

/* inline methods */

void AudioFilterSW::Processor::process_one(float &in_sample) {
	float pre = in_sample;
	in_sample = (in_sample * coeffs.b0 + hb1 * coeffs.b1 + hb2 * coeffs.b2 + ha1 * coeffs.a1 + ha2 * coeffs.a2);
	ha2 = ha1;
	hb2 = hb1;
	hb1 = pre;
	ha1 = in_sample;
}

void AudioFilterSW::Processor::process_one_interp(float &in_sample) {
	float pre = in_sample;
	in_sample = (in_sample * coeffs.b0 + hb1 * coeffs.b1 + hb2 * coeffs.b2 + ha1 * coeffs.a1 + ha2 * coeffs.a2);
	ha2 = ha1;
	hb2 = hb1;
	hb1 = pre;
	ha1 = in_sample;

	coeffs.b0 += incr_coeffs.b0;
	coeffs.b1 += incr_coeffs.b1;
	coeffs.b2 += incr_coeffs.b2;
	coeffs.a1 += incr_coeffs.a1;
	coeffs.a2 += incr_coeffs.a2;
}

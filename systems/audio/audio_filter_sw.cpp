/**************************************************************************/
/*  audio_filter_sw.cpp                                                   */

#include "audio_filter_sw.h"

#include "core/math/math_funcs.h"

void AudioFilterSW::set_mode(Mode in_mode) {
	mode = in_mode;
}

void AudioFilterSW::set_cutoff(float in_cutoff) {
	cutoff = in_cutoff;
}

void AudioFilterSW::set_resonance(float in_resonance) {
	resonance = in_resonance;
}

void AudioFilterSW::set_gain(float in_gain) {
	gain = in_gain;
}

void AudioFilterSW::set_sampling_rate(float in_srate) {
	sampling_rate = in_srate;
}

void AudioFilterSW::prepare_coefficients(Coeffs *in_coeffs) {
	int sr_limit = (sampling_rate / 2) + 512;

	double final_cutoff = (cutoff > sr_limit) ? sr_limit : cutoff;
	if (final_cutoff < 1) {
		final_cutoff = 1; //don't allow less than this
	}

	double omega = Math::TAU * final_cutoff / sampling_rate;

	double sin_v = Math::sin(omega);
	double cos_v = Math::cos(omega);

	double Q = resonance;
	if (Q <= 0.0) {
		Q = 0.0001;
	}

	if (mode == BANDPASS) {
		Q *= 2.0;
	} else if (mode == PEAK) {
		Q *= 3.0;
	}

	double tmpgain = gain;

	if (tmpgain < 0.001) {
		tmpgain = 0.001;
	}

	if (stages > 1) {
		Q = (Q > 1.0 ? Math::pow(Q, 1.0 / stages) : Q);
		tmpgain = Math::pow(tmpgain, 1.0 / (stages + 1));
	}
	double alpha = sin_v / (2 * Q);

	double a0 = 1.0 + alpha;

	switch (mode) {
		case LOWPASS: {
			in_coeffs->b0 = (1.0 - cos_v) / 2.0;
			in_coeffs->b1 = 1.0 - cos_v;
			in_coeffs->b2 = (1.0 - cos_v) / 2.0;
			in_coeffs->a1 = -2.0 * cos_v;
			in_coeffs->a2 = 1.0 - alpha;
		} break;

		case HIGHPASS: {
			in_coeffs->b0 = (1.0 + cos_v) / 2.0;
			in_coeffs->b1 = -(1.0 + cos_v);
			in_coeffs->b2 = (1.0 + cos_v) / 2.0;
			in_coeffs->a1 = -2.0 * cos_v;
			in_coeffs->a2 = 1.0 - alpha;
		} break;

		case BANDPASS: {
			in_coeffs->b0 = alpha * std::sqrt(Q + 1);
			in_coeffs->b1 = 0.0;
			in_coeffs->b2 = -alpha * std::sqrt(Q + 1);
			in_coeffs->a1 = -2.0 * cos_v;
			in_coeffs->a2 = 1.0 - alpha;
		} break;

		case NOTCH: {
			in_coeffs->b0 = 1.0;
			in_coeffs->b1 = -2.0 * cos_v;
			in_coeffs->b2 = 1.0;
			in_coeffs->a1 = -2.0 * cos_v;
			in_coeffs->a2 = 1.0 - alpha;
		} break;
		case PEAK: {
			in_coeffs->b0 = (1.0 + alpha * tmpgain);
			in_coeffs->b1 = (-2.0 * cos_v);
			in_coeffs->b2 = (1.0 - alpha * tmpgain);
			in_coeffs->a1 = -2 * cos_v;
			in_coeffs->a2 = (1 - alpha / tmpgain);
		} break;
		case BANDLIMIT: {
			//this one is extra tricky
			double hicutoff = resonance;
			double centercutoff = (cutoff + resonance) / 2.0;
			double bandwidth = (Math::log(centercutoff) - Math::log(hicutoff)) / Math::log((double)2);
			omega = Math::TAU * centercutoff / sampling_rate;
			alpha = Math::sin(omega) * Math::sinh(Math::log((double)2) / 2 * bandwidth * omega / Math::sin(omega));
			a0 = 1 + alpha;

			in_coeffs->b0 = alpha;
			in_coeffs->b1 = 0;
			in_coeffs->b2 = -alpha;
			in_coeffs->a1 = -2 * Math::cos(omega);
			in_coeffs->a2 = 1 - alpha;

		} break;
		case LOWSHELF: {
			double tmpq = Math::sqrt(Q);
			if (tmpq <= 0) {
				tmpq = 0.001;
			}
			double beta = Math::sqrt(tmpgain) / tmpq;

			a0 = (tmpgain + 1.0) + (tmpgain - 1.0) * cos_v + beta * sin_v;
			in_coeffs->b0 = tmpgain * ((tmpgain + 1.0) - (tmpgain - 1.0) * cos_v + beta * sin_v);
			in_coeffs->b1 = 2.0 * tmpgain * ((tmpgain - 1.0) - (tmpgain + 1.0) * cos_v);
			in_coeffs->b2 = tmpgain * ((tmpgain + 1.0) - (tmpgain - 1.0) * cos_v - beta * sin_v);
			in_coeffs->a1 = -2.0 * ((tmpgain - 1.0) + (tmpgain + 1.0) * cos_v);
			in_coeffs->a2 = ((tmpgain + 1.0) + (tmpgain - 1.0) * cos_v - beta * sin_v);

		} break;
		case HIGHSHELF: {
			double tmpq = Math::sqrt(Q);
			if (tmpq <= 0) {
				tmpq = 0.001;
			}
			double beta = Math::sqrt(tmpgain) / tmpq;

			a0 = (tmpgain + 1.0) - (tmpgain - 1.0) * cos_v + beta * sin_v;
			in_coeffs->b0 = tmpgain * ((tmpgain + 1.0) + (tmpgain - 1.0) * cos_v + beta * sin_v);
			in_coeffs->b1 = -2.0 * tmpgain * ((tmpgain - 1.0) + (tmpgain + 1.0) * cos_v);
			in_coeffs->b2 = tmpgain * ((tmpgain + 1.0) + (tmpgain - 1.0) * cos_v - beta * sin_v);
			in_coeffs->a1 = 2.0 * ((tmpgain - 1.0) - (tmpgain + 1.0) * cos_v);
			in_coeffs->a2 = ((tmpgain + 1.0) - (tmpgain - 1.0) * cos_v - beta * sin_v);

		} break;
	}

	in_coeffs->b0 /= a0;
	in_coeffs->b1 /= a0;
	in_coeffs->b2 /= a0;
	in_coeffs->a1 /= 0.0 - a0;
	in_coeffs->a2 /= 0.0 - a0;
}

void AudioFilterSW::set_stages(int in_stages) {
	stages = in_stages;
}

/* Fourier transform kernel to obtain response */

float AudioFilterSW::get_response(float in_freq, Coeffs *in_coeffs) {
	float freq = in_freq / sampling_rate * Math::TAU;

	float cx = in_coeffs->b0, cy = 0.0;

	cx += std::cos(freq) * in_coeffs->b1;
	cy -= std::sin(freq) * in_coeffs->b1;
	cx += std::cos(2 * freq) * in_coeffs->b2;
	cy -= std::sin(2 * freq) * in_coeffs->b2;

	float H = cx * cx + cy * cy;
	cx = 1.0;
	cy = 0.0;

	cx -= std::cos(freq) * in_coeffs->a1;
	cy += std::sin(freq) * in_coeffs->a1;
	cx -= std::cos(2 * freq) * in_coeffs->a2;
	cy += std::sin(2 * freq) * in_coeffs->a2;

	H = H / (cx * cx + cy * cy);
	return H;
}

AudioFilterSW::Processor::Processor() {
	set_filter(nullptr);
}

void AudioFilterSW::Processor::set_filter(AudioFilterSW *in_filter, bool in_clear_history) {
	if (in_clear_history) {
		ha1 = ha2 = hb1 = hb2 = 0;
	}
	filter = in_filter;
}

void AudioFilterSW::Processor::update_coeffs(int in_interp_buffer_len) {
	if (!filter) {
		return;
	}

	if (in_interp_buffer_len) { //interpolate
		Coeffs old_coeffs = coeffs;
		filter->prepare_coefficients(&coeffs);
		incr_coeffs.a1 = (coeffs.a1 - old_coeffs.a1) / in_interp_buffer_len;
		incr_coeffs.a2 = (coeffs.a2 - old_coeffs.a2) / in_interp_buffer_len;
		incr_coeffs.b0 = (coeffs.b0 - old_coeffs.b0) / in_interp_buffer_len;
		incr_coeffs.b1 = (coeffs.b1 - old_coeffs.b1) / in_interp_buffer_len;
		incr_coeffs.b2 = (coeffs.b2 - old_coeffs.b2) / in_interp_buffer_len;
		coeffs = old_coeffs;
	} else {
		filter->prepare_coefficients(&coeffs);
	}
}

void AudioFilterSW::Processor::process(float *in_samples_arg, int in_amount, int in_stride_arg, bool in_interpolate) {
	if (!filter) {
		return;
	}

	if (in_interpolate) {
		for (int i = 0; i < in_amount; i++) {
			process_one_interp(*in_samples_arg);
			in_samples_arg += in_stride_arg;
		}
	} else {
		for (int i = 0; i < in_amount; i++) {
			process_one(*in_samples_arg);
			in_samples_arg += in_stride_arg;
		}
	}
}

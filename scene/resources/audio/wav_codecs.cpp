/**************************************************************************/
/*  wav_codecs.cpp                                                        */

#include "wav_codecs.h"

#include "core/io/marshalls.h"

namespace WavCodecs {

namespace {

// The 4 bit code that moves the predicted sample closest to the target. The
// loop tries the step, half a step and a quarter step in turn, which is the
// same arithmetic as ImaPredictor::apply_nibble runs backwards.
int pick_nibble(int in_difference, int in_step) {
	int nibble = 0;
	if (in_difference < 0) {
		nibble = 8;
		in_difference = -in_difference;
	}
	for (int bit = 4; bit != 0; bit >>= 1) {
		if (in_difference >= in_step) {
			nibble |= bit;
			in_difference -= in_step;
		}
		in_step >>= 1;
	}
	return nibble;
}

int16_t to_int16_sample(float in_sample) {
	return CLAMP(in_sample * 32767.0, -32768, 32767);
}

} // namespace

bool QoaDecoder::open(const uint8_t *in_data, uint64_t in_size) {
	header = {};
	if (qoa_decode_header(in_data, in_size, &header) != 8) {
		return false;
	}
	frame_bytes = qoa_max_frame_size(&header);
	const uint32_t samples_in_frame = MIN(header.samples + 1, (uint32_t)QOA_FRAME_LEN);
	frame_samples.resize(header.channels * samples_in_frame);
	loaded_frame_offset = 0;
	return true;
}

void QoaDecoder::load_frame(const uint8_t *in_data, uint64_t in_frame_offset) {
	loaded_frame_offset = in_frame_offset;
	qoa_decode_frame(in_data + in_frame_offset, frame_bytes, &header, frame_samples.ptr(), nullptr);
}

bool encode_pcm16(const Vector<float> &in_samples, Vector<uint8_t> &out_bytes) {
	RETURN_VALUE_IF(out_bytes.resize(in_samples.size() * 2) != OK, false);

	const float *samples = in_samples.ptr();
	uint8_t *out = out_bytes.ptrw();
	for (int64_t i = 0; i < in_samples.size(); i++) {
		const int16_t value = CLAMP(samples[i] * 32768, -32768, 32767);
		encode_uint16((uint16_t)value, &out[i * 2]);
	}
	return true;
}

bool encode_pcm8(const Vector<float> &in_samples, Vector<uint8_t> &out_bytes) {
	RETURN_VALUE_IF(out_bytes.resize(in_samples.size()) != OK, false);

	const float *samples = in_samples.ptr();
	uint8_t *out = out_bytes.ptrw();
	for (int64_t i = 0; i < in_samples.size(); i++) {
		const int8_t value = CLAMP(samples[i] * 128, -128, 127);
		out[i] = (uint8_t)value;
	}
	return true;
}

void encode_ima_adpcm(const Vector<float> &in_samples, Vector<uint8_t> &out_bytes) {
	const int sample_count = in_samples.size();
	// Two nibbles share a byte, so an odd count gets one silent sample at the end.
	const int nibble_count = sample_count + (sample_count & 1);

	out_bytes.resize(nibble_count / 2 + IMA_HEADER_BYTES);
	uint8_t *out = out_bytes.ptrw();
	memset(out, 0, IMA_HEADER_BYTES);
	out += IMA_HEADER_BYTES;

	const float *in = in_samples.ptr();
	ImaPredictor predictor;
	for (int i = 0; i < nibble_count; i++) {
		const int target = (i < sample_count) ? to_int16_sample(in[i]) : 0;
		const int nibble = pick_nibble(target - predictor.predicted_sample, IMA_STEP_SIZES[predictor.step_index]);
		predictor.apply_nibble(nibble);

		if (i & 1) {
			out[i >> 1] |= nibble << 4;
		} else {
			out[i >> 1] = nibble;
		}
	}
}

void encode_ima_adpcm_stereo(const Vector<float> &in_interleaved_samples, Vector<uint8_t> &out_bytes) {
	const int64_t frame_count = in_interleaved_samples.size() / 2;
	Vector<float> left;
	Vector<float> right;
	left.resize(frame_count);
	right.resize(frame_count);

	const float *in = in_interleaved_samples.ptr();
	float *left_out = left.ptrw();
	float *right_out = right.ptrw();
	for (int64_t i = 0; i < frame_count; i++) {
		left_out[i] = in[i * 2];
		right_out[i] = in[i * 2 + 1];
	}

	Vector<uint8_t> left_bytes;
	Vector<uint8_t> right_bytes;
	encode_ima_adpcm(left, left_bytes);
	encode_ima_adpcm(right, right_bytes);

	// Both channels encode to the same length, and the decoder expects the
	// left byte first.
	const int byte_count = left_bytes.size();
	out_bytes.resize(byte_count * 2);
	uint8_t *out = out_bytes.ptrw();
	for (int i = 0; i < byte_count; i++) {
		out[i * 2] = left_bytes[i];
		out[i * 2 + 1] = right_bytes[i];
	}
}

void encode_qoa(const Vector<float> &in_samples, qoa_desc &io_header, Vector<uint8_t> &out_bytes) {
	const uint32_t channels = io_header.channels;
	const uint32_t frames_bytes = (io_header.samples + QOA_FRAME_LEN - 1) / QOA_FRAME_LEN * (QOA_LMS_LEN * 4 * channels + 8);
	const uint32_t sample_group_bytes = (io_header.samples + QOA_SLICE_LEN - 1) / QOA_SLICE_LEN * 8 * channels;
	out_bytes.resize(8 + frames_bytes + sample_group_bytes);

	// Every channel starts from the same predictor: no history and weights
	// that lean on the sample before the last one.
	for (uint32_t c = 0; c < channels; c++) {
		memset(io_header.lms[c].history, 0, sizeof(io_header.lms[c].history));
		memset(io_header.lms[c].weights, 0, sizeof(io_header.lms[c].weights));
		io_header.lms[c].weights[2] = -(1 << 13);
		io_header.lms[c].weights[3] = (1 << 14);
	}

	uint8_t *out = out_bytes.ptrw();
	out += qoa_encode_header(&io_header, out);

	const float *in = in_samples.ptr();
	TightLocalVector<int16_t> frame_pcm;
	frame_pcm.resize(QOA_FRAME_LEN * channels);
	for (uint32_t start = 0; start < io_header.samples; start += QOA_FRAME_LEN) {
		const uint32_t frame_samples = MIN((uint32_t)QOA_FRAME_LEN, io_header.samples - start);
		for (uint32_t i = 0; i < frame_samples * channels; i++) {
			frame_pcm[i] = to_int16_sample(in[start * channels + i]);
		}
		out += qoa_encode_frame(frame_pcm.ptr(), &io_header, frame_samples, out);
	}
}

} // namespace WavCodecs

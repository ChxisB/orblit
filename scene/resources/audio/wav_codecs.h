/**************************************************************************/
/*  wav_codecs.h                                                          */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/vector.h"

#include <plugins/misc/qoa.h>

// The two compressed sample formats that AudioStreamWAV can hold.
namespace WavCodecs {

// IMA ADPCM stores every sample as a 4 bit step from the sample before it.
// Encoder and decoder follow the same two numbers, a predicted sample and an
// index into the step size table, so neither number is stored in the stream.
inline constexpr int16_t IMA_STEP_SIZES[89] = {
	7, 8, 9, 10, 11, 12, 13, 14,
	16, 17, 19, 21, 23, 25, 28, 31,
	34, 37, 41, 45, 50, 55, 60, 66,
	73, 80, 88, 97, 107, 118, 130, 143,
	157, 173, 190, 209, 230, 253, 279, 307,
	337, 371, 408, 449, 494, 544, 598, 658,
	724, 796, 876, 963, 1060, 1166, 1282, 1411,
	1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024,
	3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484,
	7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
	15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
	32767
};

// How far the step index moves after each nibble. The top bit of a nibble is
// the sign, so the second half of the table repeats the first.
inline constexpr int8_t IMA_INDEX_CHANGES[16] = {
	-1, -1, -1, -1, 2, 4, 6, 8,
	-1, -1, -1, -1, 2, 4, 6, 8
};

inline constexpr int IMA_LAST_STEP_INDEX = 88;

// Every IMA stream starts with four zero bytes: two for the first predicted
// sample, one for the step index and one that is unused.
inline constexpr int IMA_HEADER_BYTES = 4;

// The state both sides of an IMA stream keep for one channel.
struct ImaPredictor {
	int step_index = 0;
	int predicted_sample = 0;

	void apply_nibble(int in_nibble) {
		const int step = IMA_STEP_SIZES[step_index];
		step_index = CLAMP(step_index + IMA_INDEX_CHANGES[in_nibble], 0, IMA_LAST_STEP_INDEX);

		// The low three bits pick which fractions of the step add up to the change.
		int change = step >> 3;
		if (in_nibble & 4) {
			change += step;
		}
		if (in_nibble & 2) {
			change += step >> 1;
		}
		if (in_nibble & 1) {
			change += step >> 2;
		}
		predicted_sample = CLAMP(predicted_sample + ((in_nibble & 8) ? -change : change), -32768, 32767);
	}
};

// Plays an IMA ADPCM stream forwards, one nibble at a time. A stereo stream
// stores the left and right bytes next to each other.
class ImaAdpcmDecoder {
	static constexpr int64_t NO_LOOP = INT64_MAX;

	ImaPredictor channels[2];
	ImaPredictor loop_channels[2];
	int64_t last_nibble = -1;
	int64_t loop_nibble = NO_LOOP;

public:
	void restart() {
		for (int c = 0; c < 2; c++) {
			channels[c] = ImaPredictor();
			loop_channels[c] = ImaPredictor();
		}
		last_nibble = -1;
		loop_nibble = NO_LOOP;
	}

	// The decoder copies its state as it passes this nibble, so a loop can
	// start again from there without decoding the stream from the beginning.
	void remember_state_at(int64_t in_nibble) {
		loop_nibble = in_nibble;
	}

	void return_to_remembered_state() {
		for (int c = 0; c < 2; c++) {
			channels[c] = loop_channels[c];
		}
		last_nibble = loop_nibble;
	}

	void decode_up_to(int64_t in_nibble, const uint8_t *in_bytes, int in_channel_count) {
		while (in_nibble > last_nibble) {
			last_nibble++;
			const int64_t byte_index = (last_nibble >> 1) * in_channel_count;
			for (int c = 0; c < in_channel_count; c++) {
				const uint8_t packed = in_bytes[byte_index + c];
				channels[c].apply_nibble((last_nibble & 1) ? (packed >> 4) : (packed & 0xF));
				if (last_nibble == loop_nibble) {
					loop_channels[c] = channels[c];
				}
			}
		}
	}

	int32_t get_predicted_sample(int in_channel) const {
		return channels[in_channel].predicted_sample;
	}
};

// Plays a QOA stream. Decoding a frame is slow, so the decoder keeps the one it
// decoded last and decodes again only when playback moves into another frame.
class QoaDecoder {
	qoa_desc header = {};
	uint32_t frame_bytes = 0;
	uint64_t loaded_frame_offset = 0;
	TightLocalVector<int16_t> frame_samples;

	void load_frame(const uint8_t *in_data, uint64_t in_frame_offset);

public:
	// Reads the file header. Returns false when the data does not start with one.
	bool open(const uint8_t *in_data, uint64_t in_size);

	void read(const uint8_t *in_data, int64_t in_sample, bool in_stereo, int32_t &out_left, int32_t &out_right) {
		const uint64_t frame_offset = 8 + in_sample / QOA_FRAME_LEN * frame_bytes;
		if (frame_offset != loaded_frame_offset) {
			load_frame(in_data, frame_offset);
		}
		const uint32_t index = (in_sample % QOA_FRAME_LEN) << (in_stereo ? 1 : 0);
		out_left = frame_samples[index];
		out_right = in_stereo ? frame_samples[index + 1] : out_left;
	}
};

// Returns false when the output cannot be allocated. 16 bit samples are
// written little endian and 8 bit samples are signed, as AudioStreamWAV stores them.
[[nodiscard]] bool encode_pcm16(const Vector<float> &in_samples, Vector<uint8_t> &out_bytes);
[[nodiscard]] bool encode_pcm8(const Vector<float> &in_samples, Vector<uint8_t> &out_bytes);

void encode_ima_adpcm(const Vector<float> &in_samples, Vector<uint8_t> &out_bytes);

// Encodes left and right apart and then interleaves the two byte streams.
void encode_ima_adpcm_stereo(const Vector<float> &in_interleaved_samples, Vector<uint8_t> &out_bytes);

// The header has to say how many samples and channels are in the data.
void encode_qoa(const Vector<float> &in_samples, qoa_desc &io_header, Vector<uint8_t> &out_bytes);

} // namespace WavCodecs

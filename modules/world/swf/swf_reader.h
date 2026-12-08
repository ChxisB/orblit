/**************************************************************************/
/*  swf_reader.h                                                          */

#pragma once

#include "swf_data.h"

// Reads the bit and byte fields of a SWF file. A read past the end gives zeros and clears ok().
class SwfReader {
	const uint8_t *data;
	int64_t size;
	int64_t bit = 0;
	bool overrun = false;

public:
	static constexpr real_t TWIP = 20.0;

	SwfReader(const uint8_t *in_data_arg, int64_t in_size_arg) :
			data(in_data_arg), size(in_size_arg) {}

	[[nodiscard]] bool ok() const { return !overrun; }
	[[nodiscard]] bool at_end() const { return (bit + 7) / 8 >= size; }
	[[nodiscard]] int64_t remaining() const { return size - (bit + 7) / 8; }
	void fail() { overrun = true; }

	void align() { bit = (bit + 7) & ~int64_t(7); }

	uint32_t bits(int in_count) {
		uint32_t value = 0;
		for (int i = 0; i < in_count; i++) {
			const int64_t byte = bit >> 3;
			if (byte >= size) {
				overrun = true;
				return 0;
			}
			value = (value << 1) | ((data[byte] >> (7 - (bit & 7))) & 1);
			bit++;
		}
		return value;
	}

	int32_t signed_bits(int in_count) {
		uint32_t value = bits(in_count);
		if (in_count > 0 && in_count < 32 && (value & (1u << (in_count - 1)))) {
			value |= ~0u << in_count;
		}
		return int32_t(value);
	}

	uint8_t u8() {
		align();
		return uint8_t(bits(8));
	}

	uint16_t u16() {
		const uint16_t low = u8();
		return low | uint16_t(u8() << 8);
	}

	uint32_t u32() {
		const uint32_t low = u16();
		return low | (uint32_t(u16()) << 16);
	}

	void skip_string() {
		while (ok() && u8() != 0) {
		}
	}

	// F5 waiver: every caller wants the sub reader and the skip together, and a split invites a missed skip.
	// A reader over the next in_length_arg bytes. This one moves past them.
	SwfReader take(int64_t in_length_arg) {
		align();
		SwfReader part(data + bit / 8, in_length_arg);
		bit += in_length_arg * 8;
		return part;
	}

	Rect2 rect() {
		align();
		const int count = bits(5);
		const int32_t x_min = signed_bits(count);
		const int32_t x_max = signed_bits(count);
		const int32_t y_min = signed_bits(count);
		const int32_t y_max = signed_bits(count);
		align();
		return Rect2(x_min / TWIP, y_min / TWIP, (x_max - x_min) / TWIP, (y_max - y_min) / TWIP);
	}

	Transform2D matrix() {
		align();
		real_t scale_x = 1.0, scale_y = 1.0, skew_0 = 0.0, skew_1 = 0.0;
		if (bits(1)) {
			const int count = bits(5);
			scale_x = signed_bits(count) / 65536.0;
			scale_y = signed_bits(count) / 65536.0;
		}
		if (bits(1)) {
			const int count = bits(5);
			skew_0 = signed_bits(count) / 65536.0;
			skew_1 = signed_bits(count) / 65536.0;
		}
		const int count = bits(5);
		const int32_t translate_x = signed_bits(count);
		const int32_t translate_y = signed_bits(count);
		align();
		return Transform2D(scale_x, skew_0, skew_1, scale_y, translate_x / TWIP, translate_y / TWIP);
	}

	Color rgb(bool in_alpha) {
		const real_t r = u8() / 255.0;
		const real_t g = u8() / 255.0;
		const real_t b = u8() / 255.0;
		return Color(r, g, b, in_alpha ? u8() / 255.0 : 1.0);
	}

	SwfColorTransform color_transform() {
		align();
		const bool has_add = bits(1);
		const bool has_mult = bits(1);
		const int count = bits(4);
		SwfColorTransform transform;
		if (has_mult) {
			transform.mult = _channels(count, 256.0);
		}
		if (has_add) {
			transform.add = _channels(count, 255.0);
		}
		align();
		return transform;
	}

private:
	Color _channels(int in_count, real_t in_divisor) {
		const real_t r = signed_bits(in_count) / in_divisor;
		const real_t g = signed_bits(in_count) / in_divisor;
		const real_t b = signed_bits(in_count) / in_divisor;
		return Color(r, g, b, signed_bits(in_count) / in_divisor);
	}
};

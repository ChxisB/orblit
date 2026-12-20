/**************************************************************************/
/*  fast_lz.cpp                                                           */

#include "fast_lz.h"

#include <cstring>

// A block is a row of instructions. The top three bits of an instruction's
// first byte give its kind:
// - 0 copies the next (low five bits + 1) bytes as they are.
// - 1 to 6 repeat (kind + 2) bytes from earlier output.
// - 7 repeats 9 bytes or more, with the extra length in the bytes that follow.
// A repeat ends with the distance back, 13 bits split over the low five bits
// and one byte. The top three bits of the first byte of a block give the level.
// Level 2 chains length bytes while they are 255, and writes a distance past
// 8191 as two more bytes.
namespace {

constexpr uint32_t MAX_LITERALS = 32;
constexpr uint32_t LONG_KIND = 7;
constexpr uint32_t MIN_MATCH = 3;
constexpr uint32_t MIN_LONG_MATCH = 9;
// The most one level 1 instruction can repeat.
constexpr uint32_t MAX_LEVEL_1_MATCH = MIN_LONG_MATCH + 255;
// Distances are stored less one. This value marks a far distance in level 2.
constexpr uint32_t FAR_MARK = 8191;
constexpr uint32_t MAX_NEAR_DISTANCE = FAR_MARK + 1;
constexpr uint32_t MAX_FAR_DISTANCE = FAR_MARK + 65535 + 1;
// A far repeat takes up to five bytes, so a shorter one saves nothing.
constexpr uint32_t MIN_FAR_MATCH = 6;
// Level 2 only pays off once there is data far enough back to point at.
constexpr int32_t LEVEL_2_SIZE = 65536;

constexpr uint32_t HASH_BITS = 13;
// Every this many misses in a row, the search steps one byte further.
constexpr uint32_t SKIP_SHIFT = 6;

// Reads four bytes and keeps the first three, so four must be readable.
uint32_t load_three(const uint8_t *in_at) {
	uint32_t word;
	memcpy(&word, in_at, 4);
#ifdef BIG_ENDIAN_ENABLED
	return word >> 8;
#else
	return word & 0x00ffffff;
#endif
}

// Copies in fixed size steps, which compile to single loads and stores. The
// last step overlaps the one before, so nothing past the end is touched. The
// source may overlap the target when it is at least eight bytes behind.
void copy_bytes(uint8_t *out_to, const uint8_t *in_from, uint32_t in_count) {
	if (in_count >= 8) {
		for (uint32_t i = 0; i + 8 < in_count; i += 8) {
			memcpy(out_to + i, in_from + i, 8);
		}
		memcpy(out_to + in_count - 8, in_from + in_count - 8, 8);
	} else if (in_count >= 4) {
		memcpy(out_to, in_from, 4);
		memcpy(out_to + in_count - 4, in_from + in_count - 4, 4);
	} else {
		for (uint32_t i = 0; i < in_count; i++) {
			out_to[i] = in_from[i];
		}
	}
}

uint32_t hash_three(uint32_t in_bytes) {
	return (in_bytes * 2654435761u) >> (32 - HASH_BITS);
}

_ALWAYS_INLINE_ uint32_t match_length(const uint8_t *in_from, const uint8_t *in_at, const uint8_t *in_end) {
	const uint8_t *at = in_at + MIN_MATCH;
	const uint8_t *from = in_from + MIN_MATCH;
	while (in_end - at >= 8 && memcmp(at, from, 8) == 0) {
		at += 8;
		from += 8;
	}
	while (at < in_end && *at == *from) {
		at++;
		from++;
	}
	return uint32_t(at - in_at);
}

uint8_t *write_literals(uint8_t *out_at, const uint8_t *in_from, uint32_t in_count, uint32_t in_left) {
	while (in_count > 0) {
		const uint32_t run = MIN(in_count, MAX_LITERALS);
		*out_at++ = run - 1;
		// A copy of fixed size is quicker than one of the exact length. With
		// that much input left, the promised output size has room for it.
		if (in_left >= MAX_LITERALS) {
			memcpy(out_at, in_from, MAX_LITERALS);
		} else {
			copy_bytes(out_at, in_from, run);
		}
		out_at += run;
		in_from += run;
		in_count -= run;
		in_left -= run;
	}
	return out_at;
}

// in_offset is the distance back, less one.
uint8_t *write_level_1_match(uint8_t *out_at, uint32_t in_length, uint32_t in_offset) {
	while (in_length > MAX_LEVEL_1_MATCH) {
		// Leaving at least a shortest match for the next instruction.
		const uint32_t part = MAX_LEVEL_1_MATCH - MIN_MATCH;
		*out_at++ = (LONG_KIND << 5) | (in_offset >> 8);
		*out_at++ = part - MIN_LONG_MATCH;
		*out_at++ = in_offset & 255;
		in_length -= part;
	}
	if (in_length < MIN_LONG_MATCH) {
		*out_at++ = ((in_length - 2) << 5) | (in_offset >> 8);
	} else {
		*out_at++ = (LONG_KIND << 5) | (in_offset >> 8);
		*out_at++ = in_length - MIN_LONG_MATCH;
	}
	*out_at++ = in_offset & 255;
	return out_at;
}

uint8_t *write_level_2_match(uint8_t *out_at, uint32_t in_length, uint32_t in_offset) {
	const uint32_t near = MIN(in_offset, FAR_MARK);
	if (in_length < MIN_LONG_MATCH) {
		*out_at++ = ((in_length - 2) << 5) | (near >> 8);
	} else {
		*out_at++ = (LONG_KIND << 5) | (near >> 8);
		uint32_t extra = in_length - MIN_LONG_MATCH;
		for (; extra >= 255; extra -= 255) {
			*out_at++ = 255;
		}
		*out_at++ = extra;
	}
	*out_at++ = near & 255;
	if (near == FAR_MARK) {
		*out_at++ = (in_offset - FAR_MARK) >> 8;
		*out_at++ = (in_offset - FAR_MARK) & 255;
	}
	return out_at;
}

// Where decoding stands. Every read and write is checked against the ends.
struct Decoder {
	const uint8_t *in;
	const uint8_t *in_end;
	uint8_t *out_start;
	uint8_t *out;
	uint8_t *out_end;
	bool level_2;

	bool read(uint32_t &out_byte) {
		if (in == in_end) {
			return false;
		}
		out_byte = *in++;
		return true;
	}

	bool copy_literals(uint32_t in_count) {
		// Both differences are positive. The casts keep 32 bit builds quiet.
		if (uint32_t(in_end - in) < in_count || uint32_t(out_end - out) < in_count) {
			return false;
		}
		copy_bytes(out, in, in_count);
		in += in_count;
		out += in_count;
		return true;
	}

	bool read_length(uint32_t in_kind, uint32_t &out_length) {
		out_length = in_kind + 2;
		if (in_kind != LONG_KIND) {
			return true;
		}
		uint32_t extra;
		do {
			// The bound on the total keeps a chain of 255s from wrapping.
			if (!read(extra) || out_length > uint32_t(out_end - out)) {
				return false;
			}
			out_length += extra;
		} while (level_2 && extra == 255);
		return true;
	}

	bool read_offset(uint32_t in_high, uint32_t &out_offset) {
		uint32_t low;
		if (!read(low)) {
			return false;
		}
		out_offset = in_high << 8 | low;
		if (!level_2 || out_offset != FAR_MARK) {
			return true;
		}
		uint32_t far_high;
		uint32_t far_low;
		if (!read(far_high) || !read(far_low)) {
			return false;
		}
		out_offset += far_high << 8 | far_low;
		return true;
	}

	bool repeat(uint32_t in_kind, uint32_t in_high) {
		uint32_t length;
		uint32_t offset;
		if (!read_length(in_kind, length) || !read_offset(in_high, offset)) {
			return false;
		}
		if (length > uint32_t(out_end - out) || offset >= uint32_t(out - out_start)) {
			return false;
		}
		const uint8_t *from = out - offset - 1;
		if (offset >= 7) {
			copy_bytes(out, from, length);
		} else if (offset == 0) {
			memset(out, *from, length);
		} else {
			// The source is so close that it repeats byte by byte.
			for (uint32_t i = 0; i < length; i++) {
				out[i] = from[i];
			}
		}
		out += length;
		return true;
	}
};

} // namespace

int32_t FastLZ::compress(const uint8_t *in_src, int32_t in_size, uint8_t *out_dst) {
	const bool level_2 = in_size >= LEVEL_2_SIZE;
	const uint32_t reach = level_2 ? MAX_FAR_DISTANCE : MAX_NEAR_DISTANCE;
	// Some decoders only take a block that ends in literals, so repeats stop one
	// byte short of the end.
	const uint32_t matchable = in_size > 0 ? in_size - 1 : 0;
	const uint8_t *end = in_src + matchable;
	const uint32_t last_start = matchable >= MIN_MATCH ? matchable - MIN_MATCH : 0;
	uint32_t seen[1 << HASH_BITS] = {};
	uint8_t *out = out_dst;
	uint32_t pending = 0; // Start of the bytes not yet written.
	uint32_t misses = 0;

	for (uint32_t at = 1; at <= last_start;) {
		const uint32_t bytes = load_three(in_src + at);
		uint32_t &slot = seen[hash_three(bytes)];
		const uint32_t from = slot;
		slot = at;
		const uint32_t distance = at - from;
		if (distance > reach || load_three(in_src + from) != bytes) {
			at += 1 + (misses++ >> SKIP_SHIFT);
			continue;
		}
		const uint32_t length = match_length(in_src + from, in_src + at, end);
		if (distance > MAX_NEAR_DISTANCE && length < MIN_FAR_MATCH) {
			at++;
			continue;
		}
		out = write_literals(out, in_src + pending, at - pending, in_size - pending);
		out = level_2 ? write_level_2_match(out, length, distance - 1) : write_level_1_match(out, length, distance - 1);
		at += length;
		pending = at;
		misses = 0;
		// The end of a repeat is often where the next one starts.
		if (at <= last_start) {
			seen[hash_three(load_three(in_src + at - 2))] = at - 2;
			seen[hash_three(load_three(in_src + at - 1))] = at - 1;
		}
	}
	out = write_literals(out, in_src + pending, in_size - pending, in_size - pending);
	if (level_2 && in_size > 0) {
		out_dst[0] |= 1 << 5;
	}
	return int32_t(out - out_dst);
}

int32_t FastLZ::decompress(const uint8_t *in_src, int32_t in_size, uint8_t *out_dst, int32_t in_dst_size) {
	if (in_size <= 0 || (in_src[0] >> 5) > 1) {
		return 0;
	}
	Decoder decoder = { in_src, in_src + in_size, out_dst, out_dst, out_dst + in_dst_size, (in_src[0] >> 5) == 1 };
	// A block opens with literals, and the level sits where their kind would.
	uint32_t opcode = *decoder.in++ & 31;
	while (true) {
		const uint32_t kind = opcode >> 5;
		const bool done = kind == 0 ? decoder.copy_literals((opcode & 31) + 1) : decoder.repeat(kind, opcode & 31);
		if (!done) {
			return 0;
		}
		if (!decoder.read(opcode)) {
			return int32_t(decoder.out - decoder.out_start);
		}
	}
}

/**************************************************************************/
/*  fast_lz.h                                                             */

#pragma once

#include "core/typedefs.h"

/**
 * The FastLZ block format, a byte oriented LZ77.
 *
 * Saved resources and network peers hold blocks in this format, so what is
 * written here must stay readable by any FastLZ decoder.
 */
class FastLZ final {
public:
	/// Writes at most in_size + in_size / 32 + 1 bytes and returns how many.
	static int32_t compress(const uint8_t *in_src, int32_t in_size, uint8_t *out_dst);
	/// Returns the bytes written, or 0 when the block is damaged or does not fit.
	[[nodiscard]] static int32_t decompress(const uint8_t *in_src, int32_t in_size, uint8_t *out_dst, int32_t in_dst_size);
};

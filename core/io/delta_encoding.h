/**************************************************************************/
/*  delta_encoding.h                                                      */

#pragma once

#include "core/containers/span.h"

#include <cstdint>

template <typename T>
class Vector;

class DeltaEncoding {
public:
	static Error encode_delta(Span<uint8_t> in_old_data, Span<uint8_t> in_new_data, Vector<uint8_t> &out_delta_arg, int in_compression_level = 19);
	static Error decode_delta(Span<uint8_t> in_old_data, Span<uint8_t> in_delta_arg, Vector<uint8_t> &out_new_data);
};

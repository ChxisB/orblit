/**************************************************************************/
/*  pe_bytes.h                                                            */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

// Builds the byte layout of PE structures. Every field is little endian.
class PeByteWriter {
	Vector<uint8_t> bytes;

public:
	PeByteWriter &u8(uint8_t in_value) {
		bytes.push_back(in_value);
		return *this;
	}

	PeByteWriter &u16(uint16_t in_value) {
		return u8(in_value & 0xff).u8(in_value >> 8);
	}

	PeByteWriter &u32(uint32_t in_value) {
		return u16(in_value & 0xffff).u16(in_value >> 16);
	}

	PeByteWriter &zeros(uint32_t in_count) {
		for (uint32_t i = 0; i < in_count; i++) {
			u8(0);
		}
		return *this;
	}

	// UTF-16 text followed by its 16 bit terminator.
	PeByteWriter &utf16_terminated(const String &in_text) {
		bytes.append_array(in_text.to_utf16_buffer());
		return u16(0);
	}

	PeByteWriter &append(const Vector<uint8_t> &in_bytes) {
		bytes.append_array(in_bytes);
		return *this;
	}

	// Structures inside a resource start on a 4 byte boundary.
	PeByteWriter &align4() {
		while (bytes.size() % 4 != 0) {
			u8(0);
		}
		return *this;
	}

	// Overwrites a value that was written as a placeholder.
	void patch_u16(int in_index, uint16_t in_value) {
		bytes.write[in_index] = in_value & 0xff;
		bytes.write[in_index + 1] = in_value >> 8;
	}

	int size() const { return bytes.size(); }
	const Vector<uint8_t> &data() const { return bytes; }
};

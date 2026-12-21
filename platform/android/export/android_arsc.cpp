/**************************************************************************/
/*  android_arsc.cpp                                                      */

#include "android_arsc.h"

#include "android_axml.h"

#include "core/io/marshalls.h"

namespace {

// The pool chunk starts right after the 12 byte table header.
constexpr uint32_t POOL_CHUNK = 12;
constexpr uint32_t POOL_SIZE_FIELD = 16;
constexpr uint32_t POOL_COUNT_FIELD = 20;
constexpr uint32_t POOL_FLAGS_FIELD = 28;
constexpr uint32_t POOL_OFFSETS = 40;
constexpr uint32_t POOL_UTF8_FLAG = 0x100;

bool has_bytes(const Vector<uint8_t> &in_bytes, uint64_t in_offset, uint64_t in_count) {
	return in_offset + in_count <= (uint64_t)in_bytes.size();
}

bool read_utf16_entry(const Vector<uint8_t> &in_bytes, uint32_t in_offset, String &out_text) {
	if (!has_bytes(in_bytes, in_offset, 2)) {
		return false;
	}
	uint32_t length = decode_uint16(in_bytes.ptr() + in_offset);
	in_offset += 2;
	if (length & 0x8000) {
		if (!has_bytes(in_bytes, in_offset, 2)) {
			return false;
		}
		length = ((length & 0x7FFF) << 16) + decode_uint16(in_bytes.ptr() + in_offset);
		in_offset += 2;
	}
	out_text = String();
	for (uint32_t i = 0; i < length; i++) {
		if (!has_bytes(in_bytes, in_offset + 2ull * i, 2)) {
			return false;
		}
		const char32_t unit = decode_uint16(in_bytes.ptr() + in_offset + 2 * i);
		if (unit == 0) {
			break;
		}
		out_text += String::chr(unit);
	}
	return true;
}

bool read_utf8_entry(const Vector<uint8_t> &in_bytes, uint32_t in_offset, String &out_text) {
	if (!has_bytes(in_bytes, in_offset, 2)) {
		return false;
	}
	// The first length counts characters and the second counts bytes. A set top bit
	// widens a length to two bytes.
	in_offset += (in_bytes[in_offset] & 0x80) ? 2 : 1;
	if (!has_bytes(in_bytes, in_offset, 1)) {
		return false;
	}
	uint32_t length = in_bytes[in_offset++];
	if (length & 0x80) {
		if (!has_bytes(in_bytes, in_offset, 1)) {
			return false;
		}
		length = ((length & 0x7F) << 8) + in_bytes[in_offset++];
	}
	if (!has_bytes(in_bytes, in_offset, length)) {
		return false;
	}
	out_text = String::utf8((const char *)in_bytes.ptr() + in_offset, length);
	return true;
}

} // namespace

bool android_arsc_read_string(const Vector<uint8_t> &in_bytes, uint32_t in_offset, bool in_utf8, String &out_text) {
	return in_utf8 ? read_utf8_entry(in_bytes, in_offset, out_text) : read_utf16_entry(in_bytes, in_offset, out_text);
}

AndroidArscStatus android_arsc_read_strings(const Vector<uint8_t> &in_table, Vector<String> &out_strings) {
	if (!has_bytes(in_table, 0, POOL_OFFSETS)) {
		return AndroidArscStatus::TRUNCATED;
	}
	const uint32_t count = decode_uint32(in_table.ptr() + POOL_COUNT_FIELD);
	const bool utf8 = decode_uint32(in_table.ptr() + POOL_FLAGS_FIELD) & POOL_UTF8_FLAG;
	if (!has_bytes(in_table, POOL_OFFSETS, 4ull * count)) {
		return AndroidArscStatus::TRUNCATED;
	}

	const uint64_t data_start = POOL_OFFSETS + 4ull * count;
	out_strings.clear();
	for (uint32_t i = 0; i < count; i++) {
		const uint64_t at = data_start + decode_uint32(in_table.ptr() + POOL_OFFSETS + 4 * i);
		String text;
		if (at > UINT32_MAX || !android_arsc_read_string(in_table, at, utf8, text)) {
			return AndroidArscStatus::TRUNCATED;
		}
		out_strings.push_back(text);
	}
	return AndroidArscStatus::OK;
}

AndroidArscStatus android_arsc_replace_strings(Vector<uint8_t> &io_table, const Vector<String> &in_strings) {
	if (!has_bytes(io_table, 0, POOL_OFFSETS)) {
		return AndroidArscStatus::TRUNCATED;
	}
	const uint32_t flags = decode_uint32(io_table.ptr() + POOL_FLAGS_FIELD);
	const uint64_t rest_start = POOL_CHUNK + (uint64_t)decode_uint32(io_table.ptr() + POOL_SIZE_FIELD);
	if (rest_start > (uint64_t)io_table.size()) {
		return AndroidArscStatus::TRUNCATED;
	}

	Vector<uint8_t> offsets;
	Vector<uint8_t> data;
	android_encode_utf16_pool(in_strings, offsets, data);

	Vector<uint8_t> out = io_table.slice(0, POOL_OFFSETS);
	out.append_array(offsets);
	out.append_array(data);
	while (out.size() % 4) {
		out.push_back(0);
	}
	// The strings are 16 bit now, so the UTF-8 flag goes away.
	encode_uint32(flags & ~POOL_UTF8_FLAG, out.ptrw() + POOL_FLAGS_FIELD);
	encode_uint32(out.size() - POOL_CHUNK, out.ptrw() + POOL_SIZE_FIELD);

	out.append_array(io_table.slice(rest_start));
	encode_uint32(out.size(), out.ptrw() + 4);
	io_table = out;
	return AndroidArscStatus::OK;
}

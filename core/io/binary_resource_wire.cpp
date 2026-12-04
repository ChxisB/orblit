/**************************************************************************/
/*  binary_resource_wire.cpp                                              */

#include "core/io/binary_resource_wire.h"

#include "core/error/error_macros.h"
#include "core/io/file_access_compressed.h"
#include "core/version.h"

namespace BinaryResourceWire {

bool Preamble::is_supported() const {
	return format <= FORMAT_VERSION && engine_major <= ORBLIT_VERSION_MAJOR;
}

String Preamble::unsupported_message(const String &in_file) const {
	return vformat("File '%s' can't be loaded, as it uses a format version (%d) or engine version (%d.%d) which are not supported by your engine version (%s).",
			in_file, format, engine_major, engine_minor, ORBLIT_VERSION_BRANCH);
}

Error open_stream(Ref<FileAccess> &io_file, bool &out_compressed) {
	uint8_t magic[4];
	io_file->get_buffer(magic, 4);
	out_compressed = false;
	if (memcmp(magic, "RSCC", 4) == 0) {
		Ref<FileAccessCompressed> decompressor;
		decompressor.instantiate();
		const Error err = decompressor->open_after_magic(io_file);
		if (err != OK) {
			return err;
		}
		io_file = decompressor;
		out_compressed = true;
		return OK;
	}
	return memcmp(magic, "RSRC", 4) == 0 ? OK : ERR_FILE_UNRECOGNIZED;
}

Preamble read_preamble(const Ref<FileAccess> &in_file) {
	Preamble preamble;
	preamble.big_endian = in_file->get_32() != 0;
	preamble.real64 = in_file->get_32() != 0;
	// Everything after these two words follows the byte order they announce.
	in_file->set_big_endian(preamble.big_endian);
	preamble.engine_major = in_file->get_32();
	preamble.engine_minor = in_file->get_32();
	preamble.format = in_file->get_32();
	return preamble;
}

void write_byte_order_words(const Ref<FileAccess> &in_file, const Preamble &in_preamble) {
	in_file->store_32(in_preamble.big_endian ? 1 : 0);
	in_file->store_32(in_preamble.real64 ? 1 : 0);
	in_file->set_big_endian(in_preamble.big_endian);
}

void write_version_words(const Ref<FileAccess> &in_file, const Preamble &in_preamble) {
	in_file->store_32(in_preamble.engine_major);
	in_file->store_32(in_preamble.engine_minor);
	in_file->store_32(in_preamble.format);
}

void write_preamble(const Ref<FileAccess> &in_file, const Preamble &in_preamble) {
	write_byte_order_words(in_file, in_preamble);
	write_version_words(in_file, in_preamble);
}

String read_counted_string(const Ref<FileAccess> &in_file, Vector<char> &io_scratch) {
	const int length = in_file->get_32();
	RETURN_VALUE_IF_MSG(length < 0 || uint64_t(length) > bytes_left(in_file), String(), "Invalid string length, corrupt binary resource.");
	if (length == 0) {
		return String();
	}
	if (length > io_scratch.size()) {
		io_scratch.resize(length);
	}
	in_file->get_buffer(reinterpret_cast<uint8_t *>(io_scratch.ptrw()), length);
	return String::utf8(io_scratch.ptr(), length);
}

// Writes the bytes of a counted string. The count includes the closing NUL.
static void write_counted_bytes(const Ref<FileAccess> &in_file, const String &in_string, uint32_t in_count_bits) {
	const CharString utf8 = in_string.utf8();
	in_file->store_32(uint32_t(utf8.length() + 1) | in_count_bits);
	in_file->store_buffer(reinterpret_cast<const uint8_t *>(utf8.get_data()), utf8.length() + 1);
}

void write_counted_string(const Ref<FileAccess> &in_file, const String &in_string) {
	write_counted_bytes(in_file, in_string, 0);
}

void write_inline_name(const Ref<FileAccess> &in_file, const String &in_name) {
	write_counted_bytes(in_file, in_name, INLINE_NAME_BIT);
}

void copy_counted_string(const Ref<FileAccess> &in_from, const Ref<FileAccess> &in_to) {
	Vector<char> scratch;
	write_counted_string(in_to, read_counted_string(in_from, scratch));
}

// Reads the header up to and including the type. Returns false for a file
// that is not a binary resource this engine can read.
static bool open_header_quietly(Ref<FileAccess> &io_file) {
	bool compressed = false;
	if (open_stream(io_file, compressed) != OK) {
		return false;
	}
	return read_preamble(io_file).is_supported();
}

String peek_resource_type(Ref<FileAccess> in_file) {
	if (!open_header_quietly(in_file)) {
		return String();
	}
	Vector<char> scratch;
	return read_counted_string(in_file, scratch);
}

String peek_script_class(Ref<FileAccess> in_file) {
	if (!open_header_quietly(in_file)) {
		return String();
	}
	Vector<char> scratch;
	static_cast<void>(read_counted_string(in_file, scratch)); // The type.
	in_file->get_64(); // Metadata offset.
	const uint32_t flags = in_file->get_32();
	in_file->get_64(); // UID.
	return (flags & FLAG_HAS_SCRIPT_CLASS) ? read_counted_string(in_file, scratch) : String();
}

void read_real_array(const Ref<FileAccess> &in_file, real_t *out_reals, uint64_t in_count) {
	static_assert(sizeof(real_t) == sizeof(float) || sizeof(real_t) == sizeof(double));
	const bool stored_as_double = in_file->real_is_double;
	if (stored_as_double == (sizeof(real_t) == sizeof(double))) {
		in_file->get_buffer(reinterpret_cast<uint8_t *>(out_reals), in_count * sizeof(real_t));
		return;
	}
	// The file was written by a build with the other precision.
	for (uint64_t i = 0; i < in_count; i++) {
		out_reals[i] = stored_as_double ? in_file->get_double() : in_file->get_float();
	}
}

void skip_padding(const Ref<FileAccess> &in_file, uint32_t in_length) {
	const uint32_t extra = 4 - (in_length % 4);
	if (extra < 4) {
		for (uint32_t i = 0; i < extra; i++) {
			in_file->get_8();
		}
	}
}

void write_padding(const Ref<FileAccess> &in_file, uint32_t in_length) {
	const uint32_t extra = 4 - (in_length % 4);
	if (extra < 4) {
		for (uint32_t i = 0; i < extra; i++) {
			in_file->store_8(0);
		}
	}
}

} // namespace BinaryResourceWire

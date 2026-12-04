/**************************************************************************/
/*  binary_resource_wire.h                                                */

#pragma once

#include "core/io/file_access.h"
#include "core/math/color.h"
#include "core/math/math_defs.h"
#include "core/string/ustring.h"

#include <cstring>
#include <type_traits>

// The byte-level vocabulary of binary resource files. The reader, the writer
// and the file rewriters all build on it, so the layout is written down once.
namespace BinaryResourceWire {

// Tags that precede every stored value. They are numbered apart from
// Variant::Type so that adding a Variant type never changes saved files.
// Tag 25 has no reader and no writer, so a file that holds it is rejected.
enum ValueTag : uint32_t {
	TAG_NIL = 1,
	TAG_BOOL = 2,
	TAG_INT = 3,
	TAG_FLOAT = 4,
	TAG_STRING = 5,
	TAG_VECTOR2 = 10,
	TAG_RECT2 = 11,
	TAG_VECTOR3 = 12,
	TAG_PLANE = 13,
	TAG_QUATERNION = 14,
	TAG_AABB = 15,
	TAG_BASIS = 16,
	TAG_TRANSFORM3D = 17,
	TAG_TRANSFORM2D = 18,
	TAG_COLOR = 20,
	TAG_ENTITY_PATH = 22,
	TAG_RID = 23,
	TAG_OBJECT = 24,
	TAG_DICTIONARY = 26,
	TAG_ARRAY = 30,
	TAG_PACKED_BYTES = 31,
	TAG_PACKED_INT32S = 32,
	TAG_PACKED_FLOAT32S = 33,
	TAG_PACKED_STRINGS = 34,
	TAG_PACKED_VECTOR3S = 35,
	TAG_PACKED_COLORS = 36,
	TAG_PACKED_VECTOR2S = 37,
	TAG_INT64 = 40,
	TAG_DOUBLE = 41,
	TAG_CALLABLE = 42,
	TAG_SIGNAL = 43,
	TAG_STRING_NAME = 44,
	TAG_VECTOR2I = 45,
	TAG_RECT2I = 46,
	TAG_VECTOR3I = 47,
	TAG_PACKED_INT64S = 48,
	TAG_PACKED_FLOAT64S = 49,
	TAG_VECTOR4 = 50,
	TAG_VECTOR4I = 51,
	TAG_PROJECTION = 52,
	TAG_PACKED_VECTOR4S = 53,
};

// How an object value points at a resource.
enum ObjectRef : uint32_t {
	REF_NONE = 0,
	// Older files: the type and path are stored in place.
	REF_EXTERNAL_PATH = 1,
	// A resource stored in the same file, by index into the internal table.
	REF_INTERNAL = 2,
	// A resource in another file, by index into the external table.
	REF_EXTERNAL_INDEX = 3,
};

// Version 2 added 64-bit floats and integers. Version 3 changed the entity
// path encoding. Version 4 added string ids for external and internal
// resources. Version 5 added the script class to the header. Version 6 added
// packed Vector4 arrays.
constexpr uint32_t FORMAT_VERSION = 6;
// Files older than this do not store what the rewriters need to patch them.
constexpr uint32_t FORMAT_FIRST_REWRITABLE = 1;
// From this version on an entity path no longer ends in a property name.
constexpr uint32_t FORMAT_ENTITY_PATH_WITHOUT_PROPERTY = 3;

enum HeaderFlag : uint32_t {
	FLAG_NAMED_SCENE_IDS = 1,
	FLAG_UIDS = 2,
	FLAG_REAL_IS_DOUBLE = 4,
	FLAG_HAS_SCRIPT_CLASS = 8,
};

// Reserved 32-bit words that follow the header fields.
constexpr int RESERVED_HEADER_WORDS = 11;

// Set on a name length when the name is stored in place and not in the string table.
constexpr uint32_t INLINE_NAME_BIT = 0x80000000;
// Set on the second word of an entity path when the path is absolute.
constexpr uint32_t ABSOLUTE_PATH_BIT = 0x8000;

// The fixed words that open every file, after the magic.
struct Preamble {
	bool big_endian = false;
	bool real64 = false;
	uint32_t engine_major = 0;
	uint32_t engine_minor = 0;
	uint32_t format = 0;

	[[nodiscard]] bool is_supported() const;
	[[nodiscard]] String unsupported_message(const String &in_file) const;
};

// Reads the magic. "RSCC" swaps io_file for a decompressing reader of the rest.
// Returns ERR_FILE_UNRECOGNIZED for any other magic, or the decompressor's error.
// It prints nothing, because callers probe files that may not be resources.
Error open_stream(Ref<FileAccess> &io_file, bool &out_compressed);

// Reads the preamble and applies its byte order to the file.
Preamble read_preamble(const Ref<FileAccess> &in_file);
// Writes the preamble and applies its byte order to the file.
void write_preamble(const Ref<FileAccess> &in_file, const Preamble &in_preamble);
// The rewriters write the two byte order words first and the versions last,
// because they check the versions in between.
void write_byte_order_words(const Ref<FileAccess> &in_file, const Preamble &in_preamble);
void write_version_words(const Ref<FileAccess> &in_file, const Preamble &in_preamble);

[[nodiscard]] inline uint64_t bytes_left(const Ref<FileAccess> &in_file) {
	return in_file->get_length() - in_file->get_position();
}

// A string is stored as a 32-bit byte count, including the closing NUL, then
// the UTF-8 bytes. The scratch buffer is reused between calls.
String read_counted_string(const Ref<FileAccess> &in_file, Vector<char> &io_scratch);
void write_counted_string(const Ref<FileAccess> &in_file, const String &in_string);
// An inline name is a counted string with INLINE_NAME_BIT set on the count.
void write_inline_name(const Ref<FileAccess> &in_file, const String &in_name);
// Copies one counted string from one file to another.
void copy_counted_string(const Ref<FileAccess> &in_from, const Ref<FileAccess> &in_to);

// What the file stores, without parsing more than the header.
// Both return an empty string when the file is not a readable resource.
String peek_resource_type(Ref<FileAccess> in_file);
String peek_script_class(Ref<FileAccess> in_file);

// Reads a value that is a plain run of reals, such as Vector3 or Transform3D.
template <typename T>
T read_real_record(const Ref<FileAccess> &in_file) {
	constexpr size_t COUNT = sizeof(T) / sizeof(real_t);
	static_assert(sizeof(T) == COUNT * sizeof(real_t), "A real record holds only reals.");
	static_assert(std::is_trivially_copyable_v<T>);
	real_t fields[COUNT];
	for (real_t &field : fields) {
		field = in_file->get_real();
	}
	T record;
	memcpy(static_cast<void *>(&record), fields, sizeof(T));
	return record;
}

template <typename T>
void write_real_record(const Ref<FileAccess> &in_file, const T &in_record) {
	constexpr size_t COUNT = sizeof(T) / sizeof(real_t);
	static_assert(sizeof(T) == COUNT * sizeof(real_t), "A real record holds only reals.");
	static_assert(std::is_trivially_copyable_v<T>);
	real_t fields[COUNT];
	memcpy(fields, static_cast<const void *>(&in_record), sizeof(T));
	for (const real_t field : fields) {
		in_file->store_real(field);
	}
}

// Reads a value that is a plain run of 32-bit integers, such as Rect2i.
template <typename T>
T read_int_record(const Ref<FileAccess> &in_file) {
	constexpr size_t COUNT = sizeof(T) / sizeof(int32_t);
	static_assert(sizeof(T) == COUNT * sizeof(int32_t), "An int record holds only 32-bit integers.");
	static_assert(std::is_trivially_copyable_v<T>);
	int32_t fields[COUNT];
	for (int32_t &field : fields) {
		field = int32_t(in_file->get_32());
	}
	T record;
	memcpy(static_cast<void *>(&record), fields, sizeof(T));
	return record;
}

template <typename T>
void write_int_record(const Ref<FileAccess> &in_file, const T &in_record) {
	constexpr size_t COUNT = sizeof(T) / sizeof(int32_t);
	static_assert(sizeof(T) == COUNT * sizeof(int32_t), "An int record holds only 32-bit integers.");
	static_assert(std::is_trivially_copyable_v<T>);
	int32_t fields[COUNT];
	memcpy(fields, static_cast<const void *>(&in_record), sizeof(T));
	for (const int32_t field : fields) {
		in_file->store_32(uint32_t(field));
	}
}

// Colors stay single precision in every build.
[[nodiscard]] inline Color read_color(const Ref<FileAccess> &in_file) {
	const float red = in_file->get_float();
	const float green = in_file->get_float();
	const float blue = in_file->get_float();
	const float alpha = in_file->get_float();
	return Color(red, green, blue, alpha);
}

inline void write_color(const Ref<FileAccess> &in_file, const Color &in_color) {
	in_file->store_float(in_color.r);
	in_file->store_float(in_color.g);
	in_file->store_float(in_color.b);
	in_file->store_float(in_color.a);
}

// Size in bytes of one real as stored in this file.
[[nodiscard]] inline uint64_t stored_real_size(const Ref<FileAccess> &in_file) {
	return in_file->real_is_double ? sizeof(double) : sizeof(float);
}

// Reads reals that were stored as float or double into the engine's real_t.
// Matching widths are read in one go. They are not byte-swapped, so packed
// arrays in big-endian files stay as they were released.
void read_real_array(const Ref<FileAccess> &in_file, real_t *out_reals, uint64_t in_count);

// Packed byte arrays are padded with zeros to a multiple of four bytes.
void skip_padding(const Ref<FileAccess> &in_file, uint32_t in_length);
void write_padding(const Ref<FileAccess> &in_file, uint32_t in_length);

} // namespace BinaryResourceWire

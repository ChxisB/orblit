/**************************************************************************/
/*  pe_fixups.cpp                                                         */

#include "pe_fixups.h"

#include "pe_image.h"

#include "core/io/file_access.h"

namespace {

// Read only data.
constexpr uint32_t PCK_CHARACTERISTICS = 0x40000000;
// Read only, discardable, initialized data.
constexpr uint32_t DEBUG_LINK_CHARACTERISTICS = 0x42000040;
constexpr uint32_t PCK_VIRTUAL_SIZE = 8;

struct RowName {
	uint8_t bytes[9] = {};
};

RowName read_row_name(const Ref<FileAccess> &in_file, const PeLayout &in_layout, int in_index) {
	RowName name;
	in_file->seek(in_layout.section_entry_offset(in_index));
	in_file->get_buffer(name.bytes, 8);
	return name;
}

int find_pck_row(const Ref<FileAccess> &in_file, const PeLayout &in_layout) {
	for (int i = 0; i < in_layout.section_count; i++) {
		const RowName name = read_row_name(in_file, in_layout, i);
		if (strcmp(reinterpret_cast<const char *>(name.bytes), "pck") == 0) {
			return i;
		}
	}
	return -1;
}

// The link text, its padding and the checksum that follows it.
uint32_t link_section_size(const CharString &in_link) {
	return in_link.size() + pe_padding(in_link.size(), 4) + 4;
}

void store_link(const Ref<FileAccess> &in_file, const CharString &in_link, uint32_t in_checksum) {
	in_file->store_buffer(reinterpret_cast<const uint8_t *>(in_link.get_data()), in_link.size());
	for (size_t i = 0; i < pe_padding(in_link.size(), 4); i++) {
		in_file->store_8(0);
	}
	in_file->store_32(in_checksum);
}

// Loads the string table, with one extra zero byte so that name lookups stop inside the buffer.
Vector<uint8_t> read_string_table(const Ref<FileAccess> &in_file, uint64_t in_offset) {
	in_file->seek(in_offset);
	const uint32_t size = in_file->get_32();
	in_file->seek(in_offset);

	Vector<uint8_t> table;
	if (table.resize_initialized(int64_t(size) + 1) != OK) {
		return Vector<uint8_t>();
	}
	in_file->get_buffer(table.ptrw(), size);
	return table;
}

bool names_debug_link(const RowName &in_name, const Vector<uint8_t> &in_strings) {
	if (in_name.bytes[0] != '/') {
		return false;
	}
	// Long section names are written as "/" and a decimal offset into the string table.
	const int64_t offset = String::utf8(reinterpret_cast<const char *>(&in_name.bytes[1]), 7).to_int();
	if (offset < 0 || offset >= in_strings.size()) {
		return false;
	}
	return strcmp(reinterpret_cast<const char *>(in_strings.ptr()) + offset, ".gnu_debuglink") == 0;
}

int find_debug_link_row(const Ref<FileAccess> &in_file, const PeLayout &in_layout, const Vector<uint8_t> &in_strings) {
	for (int i = 0; i < in_layout.section_count; i++) {
		if (names_debug_link(read_row_name(in_file, in_layout, i), in_strings)) {
			return i;
		}
	}
	return -1;
}

// The checksum sits after the zero terminated old file name and its padding.
uint32_t read_link_checksum(const Ref<FileAccess> &in_file, uint32_t in_raw_size) {
	for (uint32_t read = 1; read <= in_raw_size; read++) {
		if (in_file->get_8() == 0) {
			in_file->seek(in_file->get_position() + pe_padding(read, 4));
			return in_file->get_32();
		}
	}
	return 0;
}

struct DebugLinkMove {
	bool needed = false;
	RowName name;
	uint32_t checksum = 0;
};

// Either rewrites the section where it is, or clears it and asks for a move to the end of the file.
DebugLinkMove rewrite_debug_link(const Ref<FileAccess> &in_file, const PeLayout &in_layout, int in_row, const CharString &in_link, const RowName &in_name) {
	const int64_t row_offset = in_layout.section_entry_offset(in_row);
	in_file->seek(row_offset + 16);
	const uint32_t raw_size = in_file->get_32();
	in_file->seek(row_offset + 20);
	const uint32_t raw_pointer = in_file->get_32();
	in_file->seek(raw_pointer);

	DebugLinkMove move;
	move.checksum = read_link_checksum(in_file, raw_size);
	const uint32_t new_size = link_section_size(in_link);

	if (raw_size >= new_size && new_size < in_layout.section_alignment) {
		in_file->seek(row_offset + 8);
		in_file->store_32(new_size);
		in_file->seek(raw_pointer);
		store_link(in_file, in_link, move.checksum);
		return move;
	}

	in_file->seek(raw_pointer);
	for (uint32_t i = 0; i < raw_size; i++) {
		in_file->store_8(0);
	}
	pe_extend_virtual_size(in_file, in_layout, in_row - 1);
	move.needed = true;
	move.name = in_name;
	return move;
}

void append_debug_link_section(const Ref<FileAccess> &in_file, const PeLayout &in_layout, int in_row, const CharString &in_link, const DebugLinkMove &in_move) {
	pe_shift_rows_up(in_file, in_layout, in_row);

	in_file->seek_end();
	const uint64_t link_position = in_file->get_position();
	store_link(in_file, in_link, in_move.checksum);

	const uint32_t size = link_section_size(in_link);
	PeNewSection section;
	memcpy(section.name, in_move.name.bytes, 8);
	section.virtual_size = size;
	section.virtual_address = in_layout.image_size;
	section.raw_size = size;
	section.raw_pointer = uint32_t(link_position);
	section.characteristics = DEBUG_LINK_CHARACTERISTICS;
	pe_write_last_row(in_file, in_layout, section);
	pe_grow_image(in_file, in_layout);
}

} // namespace

PeFixupStatus pe_embed_pck_section(const String &in_path, int64_t in_start, int64_t in_size) {
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ_WRITE);
	if (file.is_null()) {
		return PeFixupStatus::CANNOT_OPEN;
	}
	const uint32_t signature = pe_signature_offset(file);
	if (signature == 0) {
		return PeFixupStatus::BAD_HEADER;
	}

	const PeLayout layout = pe_read_layout(file, signature);
	const int row = find_pck_row(file, layout);
	if (row < 0) {
		return PeFixupStatus::SECTION_MISSING;
	}

	// The old row is replaced by a new last row, so the section before it would leave a gap.
	pe_extend_virtual_size(file, layout, row - 1);
	pe_shift_rows_up(file, layout, row);

	// A small virtual size keeps the data out of memory. Zero would give trouble.
	PeNewSection section;
	memcpy(section.name, "pck", 4);
	section.virtual_size = PCK_VIRTUAL_SIZE;
	section.virtual_address = layout.image_size;
	section.raw_size = uint32_t(in_size);
	section.raw_pointer = uint32_t(in_start);
	section.characteristics = PCK_CHARACTERISTICS;
	pe_write_last_row(file, layout, section);
	pe_grow_image(file, layout);
	return PeFixupStatus::OK;
}

PeFixupStatus pe_point_debug_link(const String &in_path, const String &in_symbol_file) {
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ_WRITE);
	if (file.is_null()) {
		return PeFixupStatus::CANNOT_OPEN;
	}
	const uint32_t signature = pe_signature_offset(file);
	if (signature == 0) {
		return PeFixupStatus::BAD_HEADER;
	}

	const PeLayout layout = pe_read_layout(file, signature);
	if (layout.string_table_offset() == 0) {
		return PeFixupStatus::NO_STRING_TABLE;
	}
	const Vector<uint8_t> strings = read_string_table(file, layout.string_table_offset());
	if (strings.is_empty()) {
		return PeFixupStatus::OUT_OF_MEMORY;
	}

	const int row = find_debug_link_row(file, layout, strings);
	if (row < 0) {
		return PeFixupStatus::SECTION_MISSING;
	}

	const CharString link = in_symbol_file.utf8();
	const DebugLinkMove move = rewrite_debug_link(file, layout, row, link, read_row_name(file, layout, row));
	if (move.needed) {
		append_debug_link_section(file, layout, row, link, move);
	}
	return PeFixupStatus::OK;
}

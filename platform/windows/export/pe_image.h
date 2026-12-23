/**************************************************************************/
/*  pe_image.h                                                            */

#pragma once

#include "core/containers/vector.h"
#include "core/io/file_access.h"
#include "core/string/ustring.h"

// The signature and the file header, before the optional header.
constexpr uint32_t PE_COFF_HEADER_SIZE = 24;
constexpr uint32_t PE_SECTION_ENTRY_SIZE = 40;
constexpr uint32_t PE_PAGE_SIZE = 4096;
constexpr uint32_t PE_FILE_BLOCK_SIZE = 512;

// One row of the section table.
struct PeSection {
	String name;
	uint32_t virtual_size = 0;
	uint32_t virtual_address = 0;
	uint32_t raw_size = 0;
	uint32_t raw_pointer = 0;
	uint32_t relocations_pointer = 0;
	uint32_t line_numbers_pointer = 0;
	uint16_t relocation_count = 0;
	uint16_t line_number_count = 0;
	uint32_t characteristics = 0;

	[[nodiscard]] Vector<uint8_t> to_bytes() const;
	void read(const Ref<FileAccess> &in_file);
};

// What the sections after a resized one need to follow.
struct PeSectionShift {
	int32_t raw_delta = 0;
	uint32_t old_last_virtual_address = 0;
	// Where data after the last section starts, such as the symbol table.
	uint32_t footer_offset = 0;
};

// Gives io_sections[in_resource_index] its new sizes and moves each later section: file pointers by the
// change in raw size, addresses so that they follow the page aligned end of the one before.
[[nodiscard]] PeSectionShift pe_shift_sections_after(Vector<PeSection> &io_sections, int in_resource_index, uint32_t in_virtual_size, uint32_t in_raw_size);

// Where the parts of the headers sit. Offsets count from the start of the file.
struct PeLayout {
	uint32_t signature_offset = 0;
	uint16_t section_count = 0;
	uint32_t symbol_pointer = 0;
	uint32_t symbol_count = 0;
	uint16_t optional_header_size = 0;
	uint32_t section_alignment = 0;
	uint32_t image_size = 0;
	int64_t optional_header_offset = 0;
	int64_t section_table_offset = 0;

	[[nodiscard]] uint64_t string_table_offset() const;
	[[nodiscard]] int64_t section_entry_offset(int in_index) const;
};

// The offset of the "PE" signature, or 0 when the file is not a PE image.
[[nodiscard]] uint32_t pe_signature_offset(const Ref<FileAccess> &in_file);

// Reads the headers that both fix-ups need. The signature must already be valid.
[[nodiscard]] PeLayout pe_read_layout(const Ref<FileAccess> &in_file, uint32_t in_signature_offset);

[[nodiscard]] Vector<PeSection> pe_read_sections(const Ref<FileAccess> &in_file);

// The export architecture name for a machine field, "unknown" when it is not one we export.
[[nodiscard]] String pe_architecture_name(uint16_t in_machine);

// "invalid" when the file cannot be opened or is not a PE image.
[[nodiscard]] String pe_file_architecture(const String &in_path);

[[nodiscard]] uint32_t pe_align_up(uint32_t in_value, uint32_t in_alignment);

// Padding bytes needed to reach the next multiple of in_alignment.
[[nodiscard]] size_t pe_padding(size_t in_size, size_t in_alignment);

// The row written for a section that is added at the end of the table. The name is 8 raw bytes.
struct PeNewSection {
	uint8_t name[8] = {};
	uint32_t virtual_size = 0;
	uint32_t virtual_address = 0;
	uint32_t raw_size = 0;
	uint32_t raw_pointer = 0;
	uint32_t characteristics = 0;
};

// Lengthens the virtual size of a section so that the next one leaves no gap.
void pe_extend_virtual_size(const Ref<FileAccess> &in_file, const PeLayout &in_layout, int in_index);

// Moves every row after in_index up by one, which overwrites the row at in_index.
void pe_shift_rows_up(const Ref<FileAccess> &in_file, const PeLayout &in_layout, int in_index);

void pe_write_last_row(const Ref<FileAccess> &in_file, const PeLayout &in_layout, const PeNewSection &in_section);

// Stores the image size that includes one more section alignment.
void pe_grow_image(const Ref<FileAccess> &in_file, const PeLayout &in_layout);

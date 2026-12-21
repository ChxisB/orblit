/**************************************************************************/
/*  pe_image.cpp                                                          */

#include "pe_image.h"

namespace {

constexpr uint32_t POINTER_TO_SIGNATURE = 0x3c;
constexpr uint32_t SIGNATURE = 0x00004550;
constexpr uint32_t COFF_HEADER_SIZE = 24;
constexpr uint32_t SYMBOL_ENTRY_SIZE = 18;

constexpr int SECTION_COUNT_AT = 2;
constexpr int SYMBOL_POINTER_AT = 8;
constexpr int SYMBOL_COUNT_AT = 12;
constexpr int OPTIONAL_SIZE_AT = 16;
constexpr int ALIGNMENT_IN_OPTIONAL = 32;
constexpr int IMAGE_SIZE_IN_OPTIONAL = 56;

} // namespace

Vector<uint8_t> PeSection::to_bytes() const {
	Vector<uint8_t> bytes = name.to_utf8_buffer();
	bytes.resize_initialized(MAX(8, bytes.size()));

	const uint32_t fixed[] = { virtual_size, virtual_address, raw_size, raw_pointer, relocations_pointer, line_numbers_pointer };
	for (const uint32_t value : fixed) {
		for (int shift = 0; shift < 32; shift += 8) {
			bytes.push_back((value >> shift) & 0xff);
		}
	}
	for (const uint16_t value : { relocation_count, line_number_count }) {
		bytes.push_back(value & 0xff);
		bytes.push_back(value >> 8);
	}
	for (int shift = 0; shift < 32; shift += 8) {
		bytes.push_back((characteristics >> shift) & 0xff);
	}
	return bytes;
}

void PeSection::read(const Ref<FileAccess> &in_file) {
	uint8_t raw_name[8];
	in_file->get_buffer(raw_name, 8);
	name = String::utf8(reinterpret_cast<const char *>(raw_name), 8);
	virtual_size = in_file->get_32();
	virtual_address = in_file->get_32();
	raw_size = in_file->get_32();
	raw_pointer = in_file->get_32();
	relocations_pointer = in_file->get_32();
	line_numbers_pointer = in_file->get_32();
	relocation_count = in_file->get_16();
	line_number_count = in_file->get_16();
	characteristics = in_file->get_32();
}

PeSectionShift pe_shift_sections_after(Vector<PeSection> &io_sections, int in_resource_index, uint32_t in_virtual_size, uint32_t in_raw_size) {
	PeSection &resource = io_sections.write[in_resource_index];
	PeSectionShift shift;
	shift.raw_delta = int32_t(in_raw_size - resource.raw_size);
	resource.virtual_size = in_virtual_size;
	resource.raw_size = in_raw_size;

	// The footer start is taken after the resize. When the resized section comes last, its new size counts.
	const PeSection &last = io_sections[io_sections.size() - 1];
	shift.old_last_virtual_address = last.virtual_address;
	shift.footer_offset = last.raw_pointer + last.raw_size;

	uint32_t previous_address = resource.virtual_address;
	uint32_t previous_size = resource.virtual_size;
	for (int i = in_resource_index + 1; i < io_sections.size(); i++) {
		PeSection &section = io_sections.write[i];
		section.raw_pointer += shift.raw_delta;
		section.virtual_address = previous_address + pe_align_up(previous_size, PE_PAGE_SIZE);
		previous_address = section.virtual_address;
		previous_size = section.virtual_size;
	}
	return shift;
}

uint64_t PeLayout::string_table_offset() const {
	// The product is 32 bit on purpose, the same as the files written so far.
	return uint64_t(symbol_pointer) + uint32_t(symbol_count * SYMBOL_ENTRY_SIZE);
}

int64_t PeLayout::section_entry_offset(int in_index) const {
	return section_table_offset + int64_t(in_index) * PE_SECTION_ENTRY_SIZE;
}

uint32_t pe_signature_offset(const Ref<FileAccess> &in_file) {
	in_file->seek(POINTER_TO_SIGNATURE);
	const uint32_t offset = in_file->get_32();
	in_file->seek(offset);
	return in_file->get_32() == SIGNATURE ? offset : 0;
}

PeLayout pe_read_layout(const Ref<FileAccess> &in_file, uint32_t in_signature_offset) {
	PeLayout layout;
	layout.signature_offset = in_signature_offset;
	const int64_t coff = int64_t(in_signature_offset) + 4;

	in_file->seek(coff + SECTION_COUNT_AT);
	layout.section_count = in_file->get_16();
	in_file->seek(coff + SYMBOL_POINTER_AT);
	layout.symbol_pointer = in_file->get_32();
	in_file->seek(coff + SYMBOL_COUNT_AT);
	layout.symbol_count = in_file->get_32();
	in_file->seek(coff + OPTIONAL_SIZE_AT);
	layout.optional_header_size = in_file->get_16();

	// The optional header starts after the 2 byte characteristics field.
	layout.optional_header_offset = in_file->get_position() + 2;
	in_file->seek(layout.optional_header_offset + ALIGNMENT_IN_OPTIONAL);
	layout.section_alignment = in_file->get_32();
	in_file->seek(layout.optional_header_offset + IMAGE_SIZE_IN_OPTIONAL);
	layout.image_size = in_file->get_32();

	layout.section_table_offset = layout.optional_header_offset + layout.optional_header_size;
	return layout;
}

Vector<PeSection> pe_read_sections(const Ref<FileAccess> &in_file) {
	Vector<PeSection> sections;
	const uint32_t signature = pe_signature_offset(in_file);
	if (signature == 0) {
		return sections;
	}

	in_file->seek(signature + 6);
	const int count = in_file->get_16();
	in_file->seek(signature + 20);
	const uint16_t optional_size = in_file->get_16();
	in_file->seek(signature + COFF_HEADER_SIZE + optional_size);

	for (int i = 0; i < count; i++) {
		PeSection section;
		section.read(in_file);
		sections.push_back(section);
	}
	return sections;
}

String pe_architecture_name(uint16_t in_machine) {
	switch (in_machine) {
		case 0x014c:
			return "x86_32";
		case 0x8664:
			return "x86_64";
		case 0x01c0:
		case 0x01c4:
			return "arm32";
		case 0xaa64:
			return "arm64";
		default:
			return "unknown";
	}
}

String pe_file_architecture(const String &in_path) {
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ);
	if (file.is_null() || pe_signature_offset(file) == 0) {
		return "invalid";
	}
	// The machine field follows the signature.
	return pe_architecture_name(file->get_16());
}

uint32_t pe_align_up(uint32_t in_value, uint32_t in_alignment) {
	return in_value + pe_padding(in_value, in_alignment);
}

size_t pe_padding(size_t in_size, size_t in_alignment) {
	const size_t rest = in_size % in_alignment;
	return rest == 0 ? 0 : in_alignment - rest;
}

void pe_extend_virtual_size(const Ref<FileAccess> &in_file, const PeLayout &in_layout, int in_index) {
	const int64_t at = in_layout.section_entry_offset(in_index) + 8;
	in_file->seek(at);
	const uint32_t size = in_file->get_32();
	in_file->seek(at);
	in_file->store_32(size + in_layout.section_alignment);
}

void pe_shift_rows_up(const Ref<FileAccess> &in_file, const PeLayout &in_layout, int in_index) {
	uint8_t row[PE_SECTION_ENTRY_SIZE];
	for (int i = in_index; i < in_layout.section_count - 1; i++) {
		in_file->seek(in_layout.section_entry_offset(i + 1));
		in_file->get_buffer(row, PE_SECTION_ENTRY_SIZE);
		in_file->seek(in_layout.section_entry_offset(i));
		in_file->store_buffer(row, PE_SECTION_ENTRY_SIZE);
	}
}

void pe_write_last_row(const Ref<FileAccess> &in_file, const PeLayout &in_layout, const PeNewSection &in_section) {
	in_file->seek(in_layout.section_entry_offset(in_layout.section_count - 1));
	in_file->store_buffer(in_section.name, 8);
	in_file->store_32(in_section.virtual_size);
	in_file->store_32(in_section.virtual_address);
	in_file->store_32(in_section.raw_size);
	in_file->store_32(in_section.raw_pointer);
	// Relocations and line numbers are not used.
	in_file->store_32(0);
	in_file->store_32(0);
	in_file->store_16(0);
	in_file->store_16(0);
	in_file->store_32(in_section.characteristics);
}

void pe_grow_image(const Ref<FileAccess> &in_file, const PeLayout &in_layout) {
	in_file->seek(in_layout.optional_header_offset + IMAGE_SIZE_IN_OPTIONAL);
	in_file->store_32(in_layout.image_size + in_layout.section_alignment);
}

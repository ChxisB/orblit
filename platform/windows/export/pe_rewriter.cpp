/**************************************************************************/
/*  pe_rewriter.cpp                                                       */

#include "pe_rewriter.h"

#include "core/io/dir_access.h"

namespace {

constexpr uint32_t SYMBOL_POINTER_IN_SIGNATURE = 12;
constexpr uint32_t COFF_HEADER_SIZE = 24;
constexpr uint32_t OPTIONAL_MAGIC = 24;
constexpr uint32_t INITIALIZED_DATA_SIZE = 32;
constexpr uint32_t IMAGE_SIZE = 80;

// Offsets inside the optional header, which differ between the 32 and the 64 bit format.
struct OptionalOffsets {
	uint32_t resource_size;
	uint32_t relocation_directory;
	uint32_t section_table;

	explicit OptionalOffsets(bool in_pe32_plus) :
			resource_size(in_pe32_plus ? 132 : 116),
			relocation_directory(in_pe32_plus ? 152 : 136),
			section_table(in_pe32_plus ? 240 : 224) {}
};

// Writes the first in_size bytes to a new file and moves it over the original.
void truncate_file(const String &in_path, uint32_t in_size) {
	Error error;
	const Ref<FileAccess> source = FileAccess::open(in_path, FileAccess::READ, &error);
	if (error != OK) {
		return;
	}
	const String shortened_path = in_path + ".truncated";
	const Ref<FileAccess> shortened = FileAccess::open(shortened_path, FileAccess::WRITE, &error);
	if (error != OK) {
		return;
	}

	shortened->store_buffer(source->get_buffer(in_size));
	source->close();
	shortened->close();

	DirAccess::remove_absolute(in_path);
	DirAccess::rename_absolute(shortened_path, in_path);
}

// Adds to a 32 bit field in place.
void add_to_u32(const Ref<FileAccess> &in_file, uint64_t in_offset, uint32_t in_amount) {
	in_file->seek(in_offset);
	const uint32_t value = in_file->get_32();
	in_file->seek(in_offset);
	in_file->store_32(value + in_amount);
}

} // namespace

Error PeResourceRewriter::open(const String &in_path) {
	Error error;
	file = FileAccess::open(in_path, FileAccess::READ_WRITE, &error);
	RETURN_VALUE_IF(error != OK, ERR_CANT_OPEN);
	path = in_path;

	sections = pe_read_sections(file);
	RETURN_VALUE_IF(sections.size() < 2, ERR_CANT_OPEN);
	locate_sections();
	RETURN_VALUE_IF(sections[resource_index].name != ".rsrc", ERR_CANT_OPEN);
	RETURN_VALUE_IF(sections[relocation_index].name != ".reloc", ERR_CANT_OPEN);
	return OK;
}

void PeResourceRewriter::locate_sections() {
	// Usually the last two sections. Debug sections, the symbol table and the string table can follow them.
	resource_index = sections.size() - 2;
	relocation_index = sections.size() - 1;
	for (int i = 0; i < sections.size(); i++) {
		if (sections[i].name == ".rsrc") {
			resource_index = i;
		} else if (sections[i].name == ".reloc") {
			relocation_index = i;
		}
	}
}

Vector<Vector<uint8_t>> PeResourceRewriter::read_moved_sections() const {
	Vector<Vector<uint8_t>> moved;
	for (int i = resource_index + 1; i < sections.size(); i++) {
		file->seek(sections[i].raw_pointer);
		moved.push_back(file->get_buffer(sections[i].raw_size));
	}
	return moved;
}

Vector<uint8_t> PeResourceRewriter::read_footer(uint32_t in_footer_size) const {
	if (in_footer_size == 0) {
		return Vector<uint8_t>();
	}
	return file->get_buffer(in_footer_size);
}

Error PeResourceRewriter::patch_headers(uint32_t in_signature, const PeSectionShift &in_shift, uint32_t in_old_raw_size) const {
	const PeSection &resource = sections[resource_index];

	// The symbol table follows the sections, so it moves with them.
	file->seek(in_signature + SYMBOL_POINTER_IN_SIGNATURE);
	const uint32_t symbols_offset = file->get_32();
	if (symbols_offset > resource.raw_pointer) {
		file->seek(in_signature + SYMBOL_POINTER_IN_SIGNATURE);
		file->store_32(symbols_offset + in_shift.raw_delta);
	}

	file->seek(in_signature + OPTIONAL_MAGIC);
	const uint16_t magic = file->get_16();
	RETURN_VALUE_IF_MSG(magic != 0x10b && magic != 0x20b, ERR_CANT_OPEN, vformat("Magic number has wrong value: %04x", magic));

	add_to_u32(file, in_signature + INITIALIZED_DATA_SIZE, resource.raw_size - in_old_raw_size);
	add_to_u32(file, in_signature + IMAGE_SIZE, sections[sections.size() - 1].virtual_address - in_shift.old_last_virtual_address);

	const uint32_t optional_header = in_signature + COFF_HEADER_SIZE;
	const OptionalOffsets offsets(magic == 0x20b);
	file->seek(optional_header + offsets.resource_size);
	file->store_32(resource.virtual_size);
	file->seek(optional_header + offsets.relocation_directory);
	file->store_32(sections[relocation_index].virtual_address);
	file->store_32(sections[relocation_index].virtual_size);

	patch_section_table(optional_header, magic == 0x20b);
	return OK;
}

void PeResourceRewriter::patch_section_table(uint32_t in_optional_header, bool in_pe32_plus) const {
	const uint32_t table = in_optional_header + OptionalOffsets(in_pe32_plus).section_table;
	for (int i = resource_index; i < sections.size(); i++) {
		file->seek(table + PE_SECTION_ENTRY_SIZE * i);
		file->store_buffer(sections[i].to_bytes());
	}
}

void PeResourceRewriter::store_sections(const Vector<uint8_t> &in_resources, const Vector<Vector<uint8_t>> &in_moved, const Vector<uint8_t> &in_footer) const {
	file->seek(sections[resource_index].raw_pointer);
	file->store_buffer(in_resources);
	for (const Vector<uint8_t> &data : in_moved) {
		file->store_buffer(data);
	}
	if (!in_footer.is_empty()) {
		file->store_buffer(in_footer);
	}
}

Error PeResourceRewriter::replace_resources(const PeResourceContent &in_content) {
	const uint64_t original_size = file->get_length();
	const uint32_t old_raw_size = sections[resource_index].raw_size;

	Vector<uint8_t> resources = pe_build_resource_section(sections[resource_index].virtual_address, in_content);
	const uint32_t virtual_size = resources.size();
	resources.resize_initialized(pe_align_up(resources.size(), PE_FILE_BLOCK_SIZE));

	// The moved sections are read first, because their pointers change next.
	const Vector<Vector<uint8_t>> moved = read_moved_sections();
	const PeSectionShift shift = pe_shift_sections_after(sections, resource_index, virtual_size, resources.size());

	const uint32_t footer_size = file->get_length() - shift.footer_offset;
	file->seek(shift.footer_offset);
	const Vector<uint8_t> footer = read_footer(footer_size);

	const uint32_t signature = pe_signature_offset(file);
	RETURN_IF_ERROR(patch_headers(signature, shift, old_raw_size));
	store_sections(resources, moved, footer);

	const bool shorter = file->get_position() < original_size;
	// Closing writes out what is buffered. The caller may read the file next.
	file->close();
	if (shorter) {
		const PeSection &last = sections[sections.size() - 1];
		truncate_file(path, last.raw_pointer + last.raw_size + footer_size);
	}
	return OK;
}

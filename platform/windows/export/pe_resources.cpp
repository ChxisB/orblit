/**************************************************************************/
/*  pe_resources.cpp                                                      */

#include "pe_resources.h"

#include "pe_bytes.h"
#include "pe_image.h"

namespace {

// Resource types.
constexpr uint32_t RT_ICON = 0x03;
constexpr uint32_t RT_GROUP_ICON = 0x0e;
constexpr uint32_t RT_VERSION = 0x10;
constexpr uint32_t RT_MANIFEST = 0x18;

constexpr uint32_t LANGUAGE_ENGLISH = 0x0409;
constexpr uint32_t HIGH_BIT = 0x80000000;
constexpr uint16_t ROOT_ENTRY_COUNT = 4;
constexpr uint32_t MANIFEST_ID = 1;
constexpr uint32_t VERSION_ID = 1;

struct ManifestLine {
	int depth;
	const char *text;
};

constexpr ManifestLine MANIFEST_LINES[] = {
	{ 0, "<?xml version=\"1.0\" encoding=\"utf-8\"?>" },
	{ 0, "<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\">" },
	{ 1, "<application xmlns=\"urn:schemas-microsoft-com:asm.v3\">" },
	{ 2, "<windowsSettings xmlns:ws2=\"http://schemas.microsoft.com/SMI/2016/WindowsSettings\">" },
	{ 3, "<ws2:longPathAware>true</ws2:longPathAware>" },
	{ 2, "</windowsSettings>" },
	{ 1, "</application>" },
	{ 1, "<dependency>" },
	{ 2, "<dependentAssembly>" },
	{ 3, "<assemblyIdentity type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'/>" },
	{ 2, "</dependentAssembly>" },
	{ 1, "</dependency>" },
	{ 0, "</assembly>" },
};

void write_directory(PeByteWriter &io_writer, uint16_t in_named_count, uint16_t in_id_count) {
	// Characteristics, time stamp and version are not used.
	io_writer.zeros(12).u16(in_named_count).u16(in_id_count);
}

void write_entry(PeByteWriter &io_writer, uint32_t in_id_field, uint32_t in_target_field) {
	io_writer.u32(in_id_field).u32(in_target_field);
}

void write_branch(PeByteWriter &io_writer, uint32_t in_id, uint32_t in_directory) {
	write_entry(io_writer, in_id, in_directory | HIGH_BIT);
}

void write_leaf(PeByteWriter &io_writer, uint32_t in_language, uint32_t in_data_entry) {
	write_entry(io_writer, in_language, in_data_entry);
}

// A directory with a single entry that leads to the language directory of the same chain.
void write_single_branch(PeByteWriter &io_writer, uint32_t in_id, uint32_t in_language_directory) {
	write_directory(io_writer, 0, 1);
	write_branch(io_writer, in_id, in_language_directory);
}

void write_single_leaf(PeByteWriter &io_writer, uint32_t in_data_entry) {
	write_directory(io_writer, 0, 1);
	write_leaf(io_writer, LANGUAGE_ENGLISH, in_data_entry);
}

void write_icon_directories(PeByteWriter &io_writer, const PeResourceMap &in_map, uint32_t in_icon_count) {
	write_directory(io_writer, 0, in_icon_count);
	for (uint32_t i = 0; i < in_icon_count; i++) {
		write_branch(io_writer, i + 1, in_map.icon_language(i));
	}
	for (uint32_t i = 0; i < in_icon_count; i++) {
		write_single_leaf(io_writer, in_map.data_entry(i));
	}
}

void write_group_icon_directories(PeByteWriter &io_writer, const PeResourceMap &in_map, uint32_t in_leaf) {
	// The one named entry. Its name offset has always pointed at the manifest directory instead of
	// the name string, and Windows accepts it. Moving it would change files that were already exported.
	write_directory(io_writer, 1, 0);
	write_entry(io_writer, in_map.manifest() | HIGH_BIT, in_map.group_icon_language() | HIGH_BIT);
	write_single_leaf(io_writer, in_map.data_entry(in_leaf));
}

void write_tree(PeByteWriter &io_writer, const PeResourceMap &in_map, uint32_t in_icon_count) {
	write_directory(io_writer, 0, ROOT_ENTRY_COUNT);
	write_branch(io_writer, RT_ICON, in_map.icon_list());
	write_branch(io_writer, RT_GROUP_ICON, in_map.group_icon());
	write_branch(io_writer, RT_VERSION, in_map.version());
	write_branch(io_writer, RT_MANIFEST, in_map.manifest());

	write_icon_directories(io_writer, in_map, in_icon_count);
	write_group_icon_directories(io_writer, in_map, in_icon_count);

	write_single_branch(io_writer, VERSION_ID, in_map.version_language());
	write_single_leaf(io_writer, in_map.data_entry(in_icon_count + 1));
	write_single_branch(io_writer, MANIFEST_ID, in_map.manifest_language());
	write_single_leaf(io_writer, in_map.data_entry(in_icon_count + 2));
}

} // namespace

PeResourceMap::PeResourceMap(uint32_t in_icon_count) :
		icon_total(in_icon_count) {
	const uint32_t directory_count = 8 + in_icon_count;
	uint32_t at = 0;
	for (uint32_t i = 0; i < directory_count; i++) {
		offsets.push_back(at);
		uint32_t entries = 1;
		if (i == 0) {
			entries = ROOT_ENTRY_COUNT;
		} else if (i == 1) {
			entries = in_icon_count;
		}
		at += DIRECTORY_SIZE + entries * ENTRY_SIZE;
	}
	offsets.push_back(at);
}

String pe_default_manifest() {
	String text;
	for (const ManifestLine &line : MANIFEST_LINES) {
		if (!text.is_empty()) {
			text += "\n";
		}
		text += String("\t").repeat(line.depth) + line.text;
	}
	return text;
}

Vector<uint8_t> pe_build_resource_section(uint32_t in_virtual_address, const PeResourceContent &in_content) {
	const uint32_t icon_count = in_content.icons.images.size();
	const PeResourceMap map(icon_count);

	PeByteWriter section;
	write_tree(section, map, icon_count);
	// The name string that the group icon directory was meant to use: its length, then "ICON".
	section.u16(4).utf16_terminated("ICON");

	Vector<Vector<uint8_t>> payloads;
	for (const PeIconImage &image : in_content.icons.images) {
		payloads.push_back(image.data);
	}
	payloads.push_back(pe_build_group_icon(in_content.icons));
	payloads.push_back(pe_build_version_info(in_content.version_strings));
	payloads.push_back(in_content.manifest.to_utf8_buffer());

	uint32_t address = in_virtual_address + section.size() + payloads.size() * PeResourceMap::DATA_ENTRY_SIZE;
	for (const Vector<uint8_t> &payload : payloads) {
		section.u32(address).u32(payload.size()).zeros(8);
		address = pe_align_up(address + payload.size(), 4);
	}
	for (const Vector<uint8_t> &payload : payloads) {
		section.append(payload).align4();
	}
	return section.data();
}

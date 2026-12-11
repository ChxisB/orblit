/**************************************************************************/
/*  test_windows_export.cpp                                               */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_windows_export)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "tests/test_utils.h"

#include "platform/windows/export/pe_bytes.h"
#include "platform/windows/export/pe_fixups.h"
#include "platform/windows/export/pe_icon_group.h"
#include "platform/windows/export/pe_image.h"
#include "platform/windows/export/pe_resources.h"
#include "platform/windows/export/pe_rewriter.h"
#include "platform/windows/export/pe_version_info.h"
#include "platform/windows/export/windows_codesign.h"
#include "platform/windows/export/windows_companion_libs.h"
#include "platform/windows/export/windows_ico.h"
#include "platform/windows/export/windows_remote_scripts.h"
#include "platform/windows/export/windows_version_text.h"

namespace TestWindowsExport {

uint32_t read_u16(const Vector<uint8_t> &in_bytes, int in_at) {
	return in_bytes[in_at] | (in_bytes[in_at + 1] << 8);
}

uint32_t read_u32(const Vector<uint8_t> &in_bytes, int in_at) {
	return read_u16(in_bytes, in_at) | (read_u16(in_bytes, in_at + 2) << 16);
}

void write_u16(Vector<uint8_t> &io_bytes, int in_at, uint32_t in_value) {
	io_bytes.write[in_at] = in_value & 0xff;
	io_bytes.write[in_at + 1] = (in_value >> 8) & 0xff;
}

void write_u32(Vector<uint8_t> &io_bytes, int in_at, uint32_t in_value) {
	write_u16(io_bytes, in_at, in_value & 0xffff);
	write_u16(io_bytes, in_at + 2, in_value >> 16);
}

// The text as it is stored in a resource: UTF-16 with no terminator.
bool contains_text(const Vector<uint8_t> &in_bytes, const String &in_text) {
	const Vector<uint8_t> needle = in_text.to_utf16_buffer();
	for (int i = 0; i + needle.size() <= in_bytes.size(); i++) {
		if (memcmp(in_bytes.ptr() + i, needle.ptr(), needle.size()) == 0) {
			return true;
		}
	}
	return false;
}

struct SectionSpec {
	String name;
	uint32_t raw_size;
	uint32_t virtual_size;
	Vector<uint8_t> content;
};

// A small executable image. Each section is filled with a pattern that depends on its position.
class SyntheticPe {
public:
	static constexpr uint32_t SIGNATURE = 0x80;
	bool pe32_plus = true;
	uint16_t machine = 0x8664;
	uint16_t magic = 0;
	Vector<SectionSpec> sections;
	Vector<uint8_t> footer;
	// The COFF symbol pointer then names the start of the footer.
	bool symbols_in_footer = false;
	uint32_t symbol_count = 0;

	[[nodiscard]] Vector<uint8_t> build() const {
		const uint32_t optional_size = pe32_plus ? 240 : 224;
		const uint32_t table = SIGNATURE + 24 + optional_size;
		const uint32_t headers_end = pe_align_up(table + 40 * sections.size(), 512);

		Vector<uint8_t> image;
		image.resize_initialized(headers_end);
		image.write[0] = 'M';
		image.write[1] = 'Z';
		write_u32(image, 0x3c, SIGNATURE);
		write_u32(image, SIGNATURE, 0x4550);
		write_u16(image, SIGNATURE + 4, machine);
		write_u16(image, SIGNATURE + 6, sections.size());
		write_u32(image, SIGNATURE + 16, symbol_count);
		write_u16(image, SIGNATURE + 20, optional_size);

		const uint32_t optional = SIGNATURE + 24;
		write_u16(image, optional, magic ? magic : (pe32_plus ? 0x20b : 0x10b));
		write_u32(image, optional + 32, 0x1000);
		write_u32(image, optional + 36, 0x200);

		uint32_t address = 0x1000;
		uint32_t initialized = 0;
		for (int i = 0; i < sections.size(); i++) {
			add_section(image, i, table + 40 * i, optional, address);
			initialized += sections[i].raw_size;
			address += pe_align_up(sections[i].virtual_size, 0x1000);
		}
		write_u32(image, optional + 8, initialized);
		write_u32(image, optional + 56, address);
		if (symbols_in_footer) {
			write_u32(image, SIGNATURE + 12, image.size());
		}
		image.append_array(footer);
		return image;
	}

private:
	void add_section(Vector<uint8_t> &io_image, int in_index, uint32_t in_row, uint32_t in_optional, uint32_t in_address) const {
		const SectionSpec &spec = sections[in_index];
		const Vector<uint8_t> name = spec.name.to_utf8_buffer();
		for (int i = 0; i < name.size() && i < 8; i++) {
			io_image.write[in_row + i] = name[i];
		}
		write_u32(io_image, in_row + 8, spec.virtual_size);
		write_u32(io_image, in_row + 12, in_address);
		write_u32(io_image, in_row + 16, spec.raw_size);
		write_u32(io_image, in_row + 20, io_image.size());

		for (uint32_t i = 0; i < spec.raw_size; i++) {
			io_image.push_back(spec.content.size() > int(i) ? spec.content[i] : uint8_t((in_index * 37 + i * 7) & 0xff));
		}
		if (spec.name == ".rsrc") {
			write_u32(io_image, in_optional + (pe32_plus ? 128 : 112), in_address);
			write_u32(io_image, in_optional + (pe32_plus ? 132 : 116), spec.virtual_size);
		} else if (spec.name == ".reloc") {
			write_u32(io_image, in_optional + (pe32_plus ? 152 : 136), in_address);
			write_u32(io_image, in_optional + (pe32_plus ? 156 : 140), spec.virtual_size);
		}
	}
};

Vector<SectionSpec> standard_sections(uint32_t in_resource_raw_size = 512) {
	Vector<SectionSpec> sections;
	sections.push_back({ ".text", 1024, 1000, {} });
	sections.push_back({ ".rdata", 512, 400, {} });
	sections.push_back({ ".rsrc", in_resource_raw_size, in_resource_raw_size - 40, {} });
	sections.push_back({ ".reloc", 512, 120, {} });
	return sections;
}

class ScratchFolder {
	String path;

public:
	explicit ScratchFolder(const String &in_name) :
			path(TestUtils::get_temp_path(in_name)) {
		clear();
		DirAccess::make_dir_recursive_absolute(path);
	}

	~ScratchFolder() { clear(); }

	String file(const String &in_name) const { return path.path_join(in_name); }

	void write(const String &in_name, const Vector<uint8_t> &in_bytes) const {
		const Ref<FileAccess> out = FileAccess::open(file(in_name), FileAccess::WRITE);
		REQUIRE(out.is_valid());
		out->store_buffer(in_bytes);
	}

	Vector<uint8_t> read(const String &in_name) const {
		return FileAccess::get_file_as_bytes(file(in_name));
	}

private:
	void clear() const {
		const Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
		if (access->change_dir(path) == OK) {
			access->erase_contents_recursive();
			access->change_dir("..");
			access->remove(path);
		}
	}
};

Vector<uint8_t> ico_file(const Vector<int> &in_sizes, uint16_t in_type = 1) {
	PeByteWriter file;
	file.u16(0).u16(in_type).u16(in_sizes.size());
	uint32_t offset = 6 + 16 * in_sizes.size();
	for (const int size : in_sizes) {
		file.u8(size).u8(size).u8(0).u8(0).u16(1).u16(32).u32(10 + size).u32(offset);
		offset += 10 + size;
	}
	for (const int size : in_sizes) {
		for (int i = 0; i < 10 + size; i++) {
			file.u8(size + i);
		}
	}
	return file.data();
}

TEST_CASE("[WindowsExport] The byte writer is little endian and pads to four bytes") {
	PeByteWriter writer;
	writer.u8(1).u16(0x0302).u32(0x07060504);
	CHECK(writer.size() == 7);
	writer.align4();
	CHECK(writer.size() == 8);
	writer.align4();
	CHECK(writer.size() == 8);
	const uint8_t expected[] = { 1, 2, 3, 4, 5, 6, 7, 0 };
	for (int i = 0; i < 8; i++) {
		CHECK(writer.data()[i] == expected[i]);
	}

	writer.patch_u16(0, 0xaabb);
	CHECK(writer.data()[0] == 0xbb);
	CHECK(writer.data()[1] == 0xaa);

	PeByteWriter text;
	text.utf16_terminated("Hi");
	REQUIRE(text.size() == 6);
	CHECK(text.data()[0] == 'H');
	CHECK(text.data()[2] == 'i');
	CHECK(text.data()[4] == 0);
}

TEST_CASE("[WindowsExport] Alignment helpers round up and report the padding") {
	CHECK(pe_align_up(0, 512) == 0);
	CHECK(pe_align_up(1, 512) == 512);
	CHECK(pe_align_up(512, 512) == 512);
	CHECK(pe_align_up(513, 512) == 1024);
	CHECK(pe_padding(5, 4) == 3);
	CHECK(pe_padding(8, 4) == 0);
}

TEST_CASE("[WindowsExport] Machine fields map to the export architectures") {
	CHECK(pe_architecture_name(0x8664) == "x86_64");
	CHECK(pe_architecture_name(0x014c) == "x86_32");
	CHECK(pe_architecture_name(0x01c0) == "arm32");
	CHECK(pe_architecture_name(0x01c4) == "arm32");
	CHECK(pe_architecture_name(0xaa64) == "arm64");
	CHECK(pe_architecture_name(0x1234) == "unknown");
}

TEST_CASE("[WindowsExport] A file architecture comes from the header") {
	ScratchFolder scratch("windows_export_architecture");
	SyntheticPe image;
	image.sections = standard_sections();
	scratch.write("x64.exe", image.build());
	image.machine = 0xaa64;
	scratch.write("arm.exe", image.build());
	scratch.write("icon.ico", ico_file({ 16 }));

	CHECK(pe_file_architecture(scratch.file("x64.exe")) == "x86_64");
	CHECK(pe_file_architecture(scratch.file("arm.exe")) == "arm64");
	CHECK(pe_file_architecture(scratch.file("icon.ico")) == "invalid");
	CHECK(pe_file_architecture(scratch.file("missing.exe")) == "invalid");
}

TEST_CASE("[WindowsExport] Section rows round trip through bytes") {
	PeSection section;
	section.name = ".rsrc";
	section.virtual_size = 0x123;
	section.virtual_address = 0x4000;
	section.raw_size = 0x200;
	section.raw_pointer = 0x1c00;
	section.characteristics = 0x40000040;

	const Vector<uint8_t> bytes = section.to_bytes();
	REQUIRE(bytes.size() == 40);
	CHECK(bytes[0] == '.');
	CHECK(bytes[5] == 0);
	CHECK(read_u32(bytes, 8) == 0x123);
	CHECK(read_u32(bytes, 12) == 0x4000);
	CHECK(read_u32(bytes, 16) == 0x200);
	CHECK(read_u32(bytes, 20) == 0x1c00);
	CHECK(read_u32(bytes, 36) == 0x40000040);
}

PeSection section_row(const String &in_name, uint32_t in_address, uint32_t in_raw_size, uint32_t in_raw_pointer) {
	PeSection section;
	section.name = in_name;
	section.virtual_address = in_address;
	section.raw_size = in_raw_size;
	section.virtual_size = in_raw_size - 8;
	section.raw_pointer = in_raw_pointer;
	return section;
}

TEST_CASE("[WindowsExport] Sections after a resized one move by the size change") {
	Vector<PeSection> sections;
	sections.push_back(section_row(".text", 0x1000, 0x400, 0x400));
	sections.push_back(section_row(".rsrc", 0x3000, 0x200, 0x600));
	sections.push_back(section_row(".reloc", 0x4000, 0x100, 0x800));

	const PeSectionShift shift = pe_shift_sections_after(sections, 1, 0x1800, 0x1800);
	CHECK(shift.raw_delta == 0x1600);
	CHECK(shift.old_last_virtual_address == 0x4000);
	CHECK(shift.footer_offset == 0x900);
	CHECK(sections[1].raw_size == 0x1800);
	CHECK(sections[1].virtual_size == 0x1800);
	CHECK(sections[2].raw_pointer == 0x800 + 0x1600);
	// The next address follows the page aligned end of the resized section.
	CHECK(sections[2].virtual_address == 0x3000 + 0x2000);
	// The sections before it are not touched.
	CHECK(sections[0].raw_pointer == 0x400);
}

TEST_CASE("[WindowsExport] A version string gives four packed numbers") {
	PeFixedVersion version = pe_parse_version("1.2.3.4");
	CHECK(version.most_significant == 0x00010002);
	CHECK(version.least_significant == 0x00030004);

	version = pe_parse_version("5.6");
	CHECK(version.most_significant == 0x00050006);
	CHECK(version.least_significant == 0);

	// Each number keeps its low 16 bits.
	version = pe_parse_version("1.65537.0.0");
	CHECK(version.most_significant == 0x00010001);
}

TEST_CASE("[WindowsExport] Version information is a length prefixed tree") {
	Vector<PeVersionString> strings;
	strings.push_back({ "FileVersion", "1.2.3.4" });
	strings.push_back({ "ProductName", "Odd" });
	const Vector<uint8_t> info = pe_build_version_info(strings);

	CHECK(info.size() % 4 == 0);
	CHECK(read_u16(info, 0) == info.size());
	CHECK(read_u16(info, 2) == 52);
	CHECK(read_u16(info, 4) == 0);
	CHECK(contains_text(info, "VS_VERSION_INFO"));
	CHECK(contains_text(info, "StringFileInfo"));
	CHECK(contains_text(info, "040904b0"));
	CHECK(contains_text(info, "FileVersion"));
	CHECK(contains_text(info, "1.2.3.4"));
	CHECK(contains_text(info, "ProductName"));
	CHECK(contains_text(info, "VarFileInfo"));
	CHECK(contains_text(info, "Translation"));

	// The fixed block follows the key, which is padded to four bytes. Its signature comes first.
	const int fixed = 6 + (String("VS_VERSION_INFO").length() + 1) * 2 + 2;
	CHECK(read_u32(info, fixed) == 0xfeef04bd);
	CHECK(read_u32(info, fixed + 8) == 0x00010002);
	CHECK(read_u32(info, fixed + 12) == 0x00030004);
	// No product version was given.
	CHECK(read_u32(info, fixed + 16) == 0);
}

TEST_CASE("[WindowsExport] A string node counts its characters with the terminator") {
	Vector<PeVersionString> strings;
	strings.push_back({ "K", "abc" });
	const Vector<uint8_t> info = pe_build_version_info(strings);

	// Find the node by its key, which sits after the 6 byte header of the node.
	const Vector<uint8_t> key = String("K").to_utf16_buffer();
	int at = -1;
	for (int i = 6; i + 2 <= info.size(); i += 2) {
		if (info[i] == key[0] && info[i + 1] == key[1] && read_u16(info, i + 2) == 0 && read_u16(info, i - 6 + 2) == 4) {
			at = i - 6;
		}
	}
	REQUIRE(at >= 0);
	CHECK(read_u16(info, at + 2) == 4);
	CHECK(read_u16(info, at + 4) == 1);
}

TEST_CASE("[WindowsExport] The manifest asks for long paths and the modern common controls") {
	const String manifest = pe_default_manifest();
	CHECK(manifest.begins_with("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<assembly "));
	CHECK(manifest.ends_with("</assembly>"));
	CHECK(manifest.contains("<ws2:longPathAware>true</ws2:longPathAware>"));
	CHECK(manifest.contains("Microsoft.Windows.Common-Controls"));
	CHECK(manifest.contains("\n\t\t\t<ws2:longPathAware>"));
	CHECK(manifest.split("\n").size() == 13);
}

TEST_CASE("[WindowsExport] The resource map follows the directory order") {
	const PeResourceMap one(1);
	CHECK(one.root() == 0);
	CHECK(one.icon_list() == 48);
	CHECK(one.icon_language(0) == 72);
	CHECK(one.group_icon() == 96);
	CHECK(one.group_icon_language() == 120);
	CHECK(one.version() == 144);
	CHECK(one.version_language() == 168);
	CHECK(one.manifest() == 192);
	CHECK(one.manifest_language() == 216);
	CHECK(one.tables_size() == 240);
	CHECK(one.data_entry(0) == 252);
	CHECK(one.data_entry(2) == 284);

	const PeResourceMap three(3);
	// The icon list has three entries and there are two more language directories.
	CHECK(three.icon_language(0) == 48 + 16 + 3 * 8);
	CHECK(three.group_icon() == three.icon_language(2) + 24);
	// Eleven directories of 16 bytes, and 4 + 3 + 9 entries of 8 bytes.
	CHECK(three.tables_size() == 11 * 16 + 16 * 8);
}

TEST_CASE("[WindowsExport] The resource section holds the icons, group, version and manifest") {
	PeResourceContent content;
	PeIconImage image;
	image.width = 16;
	image.height = 16;
	image.data = Vector<uint8_t>({ 9, 8, 7, 6, 5 });
	content.icons.images.push_back(image);
	content.icons.announced_count = 1;
	content.version_strings.push_back({ "FileVersion", "1.0.0.0" });
	content.manifest = "<m/>";

	const uint32_t address = 0x5000;
	const Vector<uint8_t> section = pe_build_resource_section(address, content);
	const PeResourceMap map(1);

	CHECK(section.size() % 4 == 0);
	// Root directory: four id entries.
	CHECK(read_u16(section, 12) == 0);
	CHECK(read_u16(section, 14) == 4);
	CHECK(read_u32(section, 16) == 0x03);
	CHECK(read_u32(section, 20) == (map.icon_list() | 0x80000000));
	CHECK(read_u32(section, 24) == 0x0e);
	CHECK(read_u32(section, 32) == 0x10);
	CHECK(read_u32(section, 40) == 0x18);
	// The language directory of the icon points at the first data entry, without the high bit.
	CHECK(read_u32(section, map.icon_language(0) + 16) == 0x0409);
	CHECK(read_u32(section, map.icon_language(0) + 20) == map.data_entry(0));
	// The name string for the icon group sits between the directories and the data entries.
	CHECK(read_u16(section, map.tables_size()) == 4);

	// Data entries hold the address, the size and two zero words.
	const uint32_t icon_entry = map.data_entry(0);
	const uint32_t icon_address = read_u32(section, icon_entry);
	CHECK(read_u32(section, icon_entry + 4) == 5);
	CHECK(read_u32(section, icon_entry + 8) == 0);
	CHECK(read_u32(section, icon_entry + 12) == 0);
	const int icon_at = icon_address - address;
	CHECK(section[icon_at] == 9);
	CHECK(section[icon_at + 4] == 5);

	// The manifest is the last payload and is stored as UTF-8.
	const uint32_t manifest_entry = map.data_entry(3);
	const int manifest_at = read_u32(section, manifest_entry) - address;
	CHECK(read_u32(section, manifest_entry + 4) == 4);
	CHECK(section[manifest_at] == '<');
	CHECK(section[manifest_at + 3] == '>');

	// The group icon names picture 1.
	const int group_at = read_u32(section, map.data_entry(1)) - address;
	CHECK(read_u16(section, group_at + 2) == 1);
	CHECK(read_u16(section, group_at + 4) == 1);
	CHECK(read_u16(section, group_at + 6 + 12) == 1);
}

TEST_CASE("[WindowsExport] Icon files are read and the group directory lists each picture") {
	ScratchFolder scratch("windows_export_icon_set");
	scratch.write("three.ico", ico_file({ 16, 32, 48 }));
	scratch.write("wrong.ico", ico_file({ 16 }, 2));

	const Ref<FileAccess> file = FileAccess::open(scratch.file("three.ico"), FileAccess::READ);
	const PeIconSet set = pe_read_icon_set(file);
	REQUIRE(set.images.size() == 3);
	CHECK(set.announced_count == 3);
	CHECK(set.images[1].width == 32);
	CHECK(set.images[1].bits_per_pixel == 32);
	REQUIRE(set.images[2].data.size() == 58);
	CHECK(set.images[2].data[0] == 48);
	CHECK(set.images[2].data[1] == 49);

	const Vector<uint8_t> group = pe_build_group_icon(set);
	REQUIRE(group.size() == 6 + 14 * 3);
	CHECK(read_u16(group, 2) == 1);
	CHECK(read_u16(group, 4) == 3);
	CHECK(group[6] == 16);
	CHECK(read_u32(group, 6 + 8) == 26);
	// The last field of a row is the number of the picture resource.
	CHECK(read_u16(group, 6 + 12) == 1);
	CHECK(read_u16(group, 6 + 14 + 12) == 2);
	CHECK(read_u16(group, 6 + 28 + 12) == 3);

	MUTE_ERROR_PRINTING
	const Ref<FileAccess> wrong = FileAccess::open(scratch.file("wrong.ico"), FileAccess::READ);
	const PeIconSet empty = pe_read_icon_set(wrong);
	UNMUTE_ERROR_PRINTING
	CHECK(empty.images.is_empty());
}

TEST_CASE("[WindowsExport] The fallback icon has the six sizes and announces none") {
	const PeIconSet set = pe_fallback_icon_set();
	REQUIRE(set.images.size() == 6);
	const uint8_t sizes[] = { 16, 32, 48, 64, 128, 0 };
	for (int i = 0; i < 6; i++) {
		CHECK(set.images[i].width == sizes[i]);
		CHECK(set.images[i].bits_per_pixel == 24);
		// PNG data starts with the PNG signature.
		REQUIRE(set.images[i].data.size() > 8);
		CHECK(set.images[i].data[1] == 'P');
		CHECK(set.images[i].data[2] == 'N');
		CHECK(set.images[i].data[3] == 'G');
	}
	// Executables made so far carry a group directory with a picture count of 0.
	CHECK(set.announced_count == 0);
	CHECK(read_u16(pe_build_group_icon(set), 4) == 0);
}

TEST_CASE("[WindowsExport] Resources are swapped in a 64 bit image and later sections move") {
	ScratchFolder scratch("windows_export_swap64");
	SyntheticPe image;
	image.sections = standard_sections();
	scratch.write("a.exe", image.build());
	const Vector<uint8_t> before = scratch.read("a.exe");
	const Vector<PeSection> old_sections = [&]() {
		const Ref<FileAccess> file = FileAccess::open(scratch.file("a.exe"), FileAccess::READ);
		return pe_read_sections(file);
	}();

	PeResourceContent content;
	content.icons = pe_fallback_icon_set();
	content.version_strings.push_back({ "ProductName", "Swap" });
	content.manifest = pe_default_manifest();

	PeResourceRewriter rewriter;
	REQUIRE(rewriter.open(scratch.file("a.exe")) == OK);
	REQUIRE(rewriter.replace_resources(content) == OK);

	const Ref<FileAccess> file = FileAccess::open(scratch.file("a.exe"), FileAccess::READ);
	const Vector<PeSection> sections = pe_read_sections(file);
	REQUIRE(sections.size() == 4);
	CHECK(sections[2].name == ".rsrc");
	CHECK(sections[2].raw_size % 512 == 0);
	CHECK(sections[2].raw_size >= sections[2].virtual_size);
	CHECK(sections[2].virtual_address == old_sections[2].virtual_address);
	CHECK(sections[2].raw_pointer == old_sections[2].raw_pointer);

	// The relocation section is the same bytes at a new place.
	const int32_t delta = int32_t(sections[2].raw_size) - int32_t(old_sections[2].raw_size);
	CHECK(sections[3].raw_pointer == old_sections[3].raw_pointer + delta);
	CHECK(sections[3].virtual_address == sections[2].virtual_address + pe_align_up(sections[2].virtual_size, 0x1000));
	const Vector<uint8_t> after = scratch.read("a.exe");
	CHECK(memcmp(after.ptr() + sections[3].raw_pointer, before.ptr() + old_sections[3].raw_pointer, 512) == 0);
	CHECK(memcmp(after.ptr() + sections[0].raw_pointer, before.ptr() + old_sections[0].raw_pointer, 1024) == 0);

	// The headers follow the new sizes.
	const uint32_t optional = SyntheticPe::SIGNATURE + 24;
	CHECK(read_u32(after, optional + 132) == sections[2].virtual_size);
	CHECK(read_u32(after, optional + 152) == sections[3].virtual_address);
	CHECK(read_u32(after, optional + 156) == sections[3].virtual_size);
	CHECK(read_u32(after, optional + 8) == read_u32(before, optional + 8) + delta);
	CHECK(read_u32(after, optional + 56) == sections[3].virtual_address + pe_align_up(sections[3].virtual_size, 0x1000));
	CHECK(after.size() == before.size() + delta);
}

TEST_CASE("[WindowsExport] A 32 bit image uses the 32 bit header offsets") {
	ScratchFolder scratch("windows_export_swap32");
	SyntheticPe image;
	image.pe32_plus = false;
	image.sections = standard_sections();
	scratch.write("a.exe", image.build());

	PeResourceContent content;
	content.icons = pe_fallback_icon_set();
	content.manifest = "<m/>";

	PeResourceRewriter rewriter;
	REQUIRE(rewriter.open(scratch.file("a.exe")) == OK);
	REQUIRE(rewriter.replace_resources(content) == OK);

	const Vector<uint8_t> after = scratch.read("a.exe");
	const Ref<FileAccess> file = FileAccess::open(scratch.file("a.exe"), FileAccess::READ);
	const Vector<PeSection> sections = pe_read_sections(file);
	const uint32_t optional = SyntheticPe::SIGNATURE + 24;
	CHECK(read_u32(after, optional + 116) == sections[2].virtual_size);
	CHECK(read_u32(after, optional + 136) == sections[3].virtual_address);
}

TEST_CASE("[WindowsExport] Data after the last section follows the move and the file shrinks when the section does") {
	ScratchFolder scratch("windows_export_shrink");
	SyntheticPe image;
	image.sections = standard_sections(40960);
	for (int i = 0; i < 90; i++) {
		image.footer.push_back(i);
	}
	image.symbols_in_footer = true;
	image.symbol_count = 5;
	scratch.write("a.exe", image.build());
	const Vector<uint8_t> before = scratch.read("a.exe");

	PeResourceContent content;
	content.icons = pe_fallback_icon_set();
	content.manifest = "<m/>";
	PeResourceRewriter rewriter;
	REQUIRE(rewriter.open(scratch.file("a.exe")) == OK);
	REQUIRE(rewriter.replace_resources(content) == OK);

	const Vector<uint8_t> after = scratch.read("a.exe");
	CHECK(after.size() < before.size());
	// The footer is the end of the file, and the symbol pointer names its new start.
	for (int i = 0; i < 90; i++) {
		CHECK(after[after.size() - 90 + i] == i);
	}
	CHECK(read_u32(after, SyntheticPe::SIGNATURE + 12) == after.size() - 90);
}

TEST_CASE("[WindowsExport] Images that cannot take new resources are refused") {
	ScratchFolder scratch("windows_export_refuse");
	PeResourceRewriter rewriter;
	MUTE_ERROR_PRINTING

	SyntheticPe no_resources;
	no_resources.sections.push_back({ ".text", 1024, 1000, {} });
	no_resources.sections.push_back({ ".data", 512, 300, {} });
	no_resources.sections.push_back({ ".reloc", 512, 120, {} });
	scratch.write("none.exe", no_resources.build());
	CHECK(rewriter.open(scratch.file("none.exe")) == ERR_CANT_OPEN);

	SyntheticPe single;
	single.sections.push_back({ ".text", 1024, 1000, {} });
	scratch.write("single.exe", single.build());
	CHECK(rewriter.open(scratch.file("single.exe")) == ERR_CANT_OPEN);

	scratch.write("icon.ico", ico_file({ 16 }));
	CHECK(rewriter.open(scratch.file("icon.ico")) == ERR_CANT_OPEN);
	CHECK(rewriter.open(scratch.file("absent.exe")) == ERR_CANT_OPEN);

	SyntheticPe bad_magic;
	bad_magic.magic = 0x1234;
	bad_magic.sections = standard_sections();
	scratch.write("magic.exe", bad_magic.build());
	PeResourceContent content;
	content.manifest = "<m/>";
	REQUIRE(rewriter.open(scratch.file("magic.exe")) == OK);
	CHECK(rewriter.replace_resources(content) == ERR_CANT_OPEN);
	UNMUTE_ERROR_PRINTING
}

Vector<uint8_t> pck_image(int in_position, bool in_pe32_plus = true) {
	Vector<uint8_t> pck;
	for (int i = 0; i < 600; i++) {
		pck.push_back(i & 0xff);
	}
	SyntheticPe image;
	image.pe32_plus = in_pe32_plus;
	image.sections = standard_sections();
	if (in_position >= 0) {
		image.sections.insert(in_position, { "pck", 600, 8, pck });
	}
	return image.build();
}

PeSection row_at(const Vector<uint8_t> &in_image, int in_index) {
	PeSection section;
	const int at = SyntheticPe::SIGNATURE + 24 + 240 + 40 * in_index;
	section.virtual_size = read_u32(in_image, at + 8);
	section.virtual_address = read_u32(in_image, at + 12);
	section.raw_size = read_u32(in_image, at + 16);
	section.raw_pointer = read_u32(in_image, at + 20);
	section.characteristics = read_u32(in_image, at + 36);
	section.name = String::utf8(reinterpret_cast<const char *>(in_image.ptr() + at), 3);
	return section;
}

TEST_CASE("[WindowsExport] The pck row moves to the end of the table and points at the embedded data") {
	ScratchFolder scratch("windows_export_pck");
	scratch.write("a.exe", pck_image(2));
	const Vector<uint8_t> before = scratch.read("a.exe");

	REQUIRE(pe_embed_pck_section(scratch.file("a.exe"), 4096, 1234) == PeFixupStatus::OK);
	const Vector<uint8_t> after = scratch.read("a.exe");

	// The rows after the old pck row moved up, and pck is now last.
	CHECK(row_at(after, 2).name == ".rs");
	const PeSection last = row_at(after, 4);
	CHECK(last.name == "pck");
	CHECK(last.virtual_size == 8);
	CHECK(last.raw_size == 1234);
	CHECK(last.raw_pointer == 4096);
	CHECK(last.characteristics == 0x40000000);
	CHECK(last.virtual_address == read_u32(before, SyntheticPe::SIGNATURE + 24 + 56));
	// The section before the old row grew to leave no gap, and the image grew by one alignment.
	CHECK(row_at(after, 1).virtual_size == row_at(before, 1).virtual_size + 0x1000);
	CHECK(read_u32(after, SyntheticPe::SIGNATURE + 24 + 56) == read_u32(before, SyntheticPe::SIGNATURE + 24 + 56) + 0x1000);
}

TEST_CASE("[WindowsExport] The pck fix-up reports what is wrong with the file") {
	ScratchFolder scratch("windows_export_pck_status");
	scratch.write("none.exe", pck_image(-1));
	scratch.write("icon.ico", ico_file({ 16 }));

	CHECK(pe_embed_pck_section(scratch.file("none.exe"), 1, 1) == PeFixupStatus::SECTION_MISSING);
	CHECK(pe_embed_pck_section(scratch.file("icon.ico"), 1, 1) == PeFixupStatus::BAD_HEADER);
	CHECK(pe_embed_pck_section(scratch.file("absent.exe"), 1, 1) == PeFixupStatus::CANNOT_OPEN);
}

// The string table holds ".gnu_debuglink" at offset 4, after its size field.
Vector<uint8_t> debug_link_image(uint32_t in_raw_size, const String &in_section_name, const String &in_table_text = ".gnu_debuglink", bool in_terminated = true) {
	PeByteWriter strings;
	const String name = in_table_text;
	strings.u32(4 + name.length() + (in_terminated ? 1 : 0));
	for (int i = 0; i < name.length(); i++) {
		strings.u8(name[i]);
	}
	if (in_terminated) {
		strings.u8(0);
	}

	// A file name, its padding and a checksum.
	PeByteWriter link;
	link.append(String("old.debug").to_utf8_buffer()).u8(0).align4().u32(0xdeadbeef);
	Vector<uint8_t> raw = link.data();
	raw.resize_initialized(in_raw_size);

	SyntheticPe image;
	image.sections = standard_sections();
	image.sections.push_back({ in_section_name, in_raw_size, in_raw_size, raw });
	image.symbol_count = 2;
	image.symbols_in_footer = true;
	image.footer.resize_initialized(36);
	image.footer.append_array(strings.data());
	return image.build();
}

TEST_CASE("[WindowsExport] A short debug link is rewritten where it is") {
	ScratchFolder scratch("windows_export_link_inplace");
	scratch.write("a.exe", debug_link_image(64, "/4"));
	const Vector<uint8_t> before = scratch.read("a.exe");

	REQUIRE(pe_point_debug_link(scratch.file("a.exe"), "new.debug") == PeFixupStatus::OK);
	const Vector<uint8_t> after = scratch.read("a.exe");

	// "new.debug" and its terminator take 10 bytes, padded to 12, then the old checksum.
	const PeSection row = row_at(after, 4);
	CHECK(row.virtual_size == 16);
	CHECK(after.size() == before.size());
	const int data = row_at(before, 4).raw_pointer;
	CHECK(memcmp(after.ptr() + data, "new.debug", 9) == 0);
	CHECK(read_u32(after, data + 12) == 0xdeadbeef);
}

TEST_CASE("[WindowsExport] A long debug link moves the section to the end of the file") {
	ScratchFolder scratch("windows_export_link_move");
	scratch.write("a.exe", debug_link_image(16, "/4"));
	const Vector<uint8_t> before = scratch.read("a.exe");
	const String long_name = "a_symbol_file_with_a_rather_long_name.debug";

	REQUIRE(pe_point_debug_link(scratch.file("a.exe"), long_name) == PeFixupStatus::OK);
	const Vector<uint8_t> after = scratch.read("a.exe");

	// The name and its terminator are padded to four bytes, then the checksum follows.
	const int size = ((long_name.length() + 4) & ~3) + 4;
	CHECK(after.size() == before.size() + size);
	const PeSection last = row_at(after, 4);
	CHECK(last.raw_size == uint32_t(size));
	CHECK(last.raw_pointer == before.size());
	CHECK(last.characteristics == 0x42000040);
	CHECK(memcmp(after.ptr() + last.raw_pointer, long_name.utf8().get_data(), long_name.length()) == 0);
	CHECK(read_u32(after, after.size() - 4) == 0xdeadbeef);
}

TEST_CASE("[WindowsExport] The debug link fix-up reports what is wrong with the file") {
	ScratchFolder scratch("windows_export_link_status");
	scratch.write("other.exe", debug_link_image(64, "/19"));
	scratch.write("plain.exe", debug_link_image(64, "plain"));
	scratch.write("icon.ico", ico_file({ 16 }));

	CHECK(pe_point_debug_link(scratch.file("other.exe"), "x") == PeFixupStatus::SECTION_MISSING);
	CHECK(pe_point_debug_link(scratch.file("plain.exe"), "x") == PeFixupStatus::SECTION_MISSING);
	CHECK(pe_point_debug_link(scratch.file("icon.ico"), "x") == PeFixupStatus::BAD_HEADER);
	CHECK(pe_point_debug_link(scratch.file("absent.exe"), "x") == PeFixupStatus::CANNOT_OPEN);

	SyntheticPe no_symbols;
	no_symbols.sections = standard_sections();
	scratch.write("nosym.exe", no_symbols.build());
	CHECK(pe_point_debug_link(scratch.file("nosym.exe"), "x") == PeFixupStatus::NO_STRING_TABLE);
}

TEST_CASE("[WindowsExport] A string table that is cut short is not read past its end") {
	ScratchFolder scratch("windows_export_link_cut");
	// The table ends in the middle of a longer name, with no terminator.
	scratch.write("cut.exe", debug_link_image(64, "/4", ".gnu_debuglink_with_more", false));
	CHECK(pe_point_debug_link(scratch.file("cut.exe"), "x") == PeFixupStatus::SECTION_MISSING);
	scratch.write("far.exe", debug_link_image(64, "/9999999"));
	CHECK(pe_point_debug_link(scratch.file("far.exe"), "x") == PeFixupStatus::SECTION_MISSING);
	scratch.write("negative.exe", debug_link_image(64, "/-5"));
	CHECK(pe_point_debug_link(scratch.file("negative.exe"), "x") == PeFixupStatus::SECTION_MISSING);
}

TEST_CASE("[WindowsExport] Icon pictures are written for the exported sizes only") {
	ScratchFolder scratch("windows_export_ico");
	WindowsIconImages images;
	images[16].data = Vector<uint8_t>({ 1, 2, 3 });
	images[0].data = Vector<uint8_t>({ 4, 5 });
	images[0].bits_per_pixel = 24;
	// 20 pixels is not an exported size.
	images[20].data = Vector<uint8_t>({ 9 });

	const Vector<int> missing = windows_ico_missing_sizes(images);
	REQUIRE(missing.size() == 4);
	CHECK(missing[0] == 32);
	CHECK(missing[3] == 128);
	REQUIRE(windows_ico_write(scratch.file("out.ico"), images) == OK);

	const Vector<uint8_t> file = scratch.read("out.ico");
	CHECK(read_u16(file, 2) == 1);
	CHECK(read_u16(file, 4) == 2);
	// The rows come in the order of the exported sizes, and 256 pixels (0) comes last.
	CHECK(file[6] == 16);
	CHECK(read_u32(file, 6 + 8) == 3);
	CHECK(read_u32(file, 6 + 12) == 6 + 32);
	CHECK(file[6 + 16] == 0);
	CHECK(read_u16(file, 6 + 16 + 6) == 24);
	CHECK(read_u32(file, 6 + 16 + 12) == 6 + 32 + 3);
	CHECK(file.size() == 6 + 32 + 3 + 2);

	WindowsIconImages read_back;
	REQUIRE(windows_ico_read(scratch.file("out.ico"), read_back) == OK);
	CHECK(read_back.size() == 2);
	REQUIRE(read_back[16].data.size() == 3);
	CHECK(read_back[16].data[2] == 3);
	CHECK(read_back[0].bits_per_pixel == 24);
}

TEST_CASE("[WindowsExport] Icon files with nothing usable are refused") {
	ScratchFolder scratch("windows_export_ico_refuse");
	WindowsIconImages none;
	MUTE_ERROR_PRINTING
	CHECK(windows_ico_write(scratch.file("none.ico"), none) == ERR_CANT_OPEN);
	UNMUTE_ERROR_PRINTING
	CHECK_FALSE(FileAccess::exists(scratch.file("none.ico")));

	scratch.write("wrong.ico", ico_file({ 16 }, 2));
	WindowsIconImages images;
	MUTE_ERROR_PRINTING
	CHECK(windows_ico_read(scratch.file("wrong.ico"), images) == ERR_CANT_OPEN);
	UNMUTE_ERROR_PRINTING
	CHECK(windows_ico_read(scratch.file("absent.ico"), images) != OK);
}

TEST_CASE("[WindowsExport] Pictures that are not square are skipped when reading") {
	ScratchFolder scratch("windows_export_ico_square");
	Vector<uint8_t> file = ico_file({ 16, 32 });
	// Make the second row 32 wide and 31 high.
	file.write[6 + 16 + 1] = 31;
	scratch.write("odd.ico", file);

	WindowsIconImages images;
	REQUIRE(windows_ico_read(scratch.file("odd.ico"), images) == OK);
	CHECK(images.size() == 1);
	CHECK(images.has(16));
}

TEST_CASE("[WindowsExport] One source image is scaled to every exported size") {
	Ref<Image> source = Image::create_empty(300, 300, false, Image::FORMAT_RGBA8);
	source->fill(Color(0.2, 0.4, 0.8, 1));

	WindowsIconImages images;
	REQUIRE(windows_ico_render(source, Image::INTERPOLATE_LANCZOS, images) == OK);
	CHECK(images.size() == 6);
	CHECK(windows_ico_missing_sizes(images).is_empty());

	Ref<Image> decoded;
	decoded.instantiate();
	REQUIRE(decoded->load_png_from_buffer(images[48].data) == OK);
	CHECK(decoded->get_width() == 48);
	REQUIRE(decoded->load_png_from_buffer(images[0].data) == OK);
	CHECK(decoded->get_width() == 256);
	CHECK(windows_icon_pixels(0) == 256);
	CHECK(windows_icon_pixels(48) == 48);
}

String joined(const WindowsSignArguments &in_result) {
	Vector<String> arguments;
	for (const String &argument : in_result.arguments) {
		arguments.push_back(argument);
	}
	return String("|").join(arguments);
}

TEST_CASE("[WindowsExport] Signing arguments follow the osslsigncode syntax") {
	WindowsSignOptions options;
	options.identity = "id.p12";
	options.password = "pw";
	options.timestamp = true;
	options.timestamp_url = "http://ts";
	options.description = "desc";
	options.custom_options = PackedStringArray({ " --foo ", "   ", "bar" });
	options.path = "/x/app.exe";

	WindowsSignArguments result = windows_sign_arguments(options);
	REQUIRE(result.problem == WindowsSignProblem::NONE);
	CHECK(joined(result) == "sign|-pkcs12|id.p12|-pass|pw|-ts|http://ts|-h|sha256|-n|desc|--foo|bar|-in|/x/app.exe|-out|/x/app.exe_signed");

	// No password, no timestamp, SHA1.
	options.password = "";
	options.timestamp = false;
	options.description = "";
	options.custom_options = PackedStringArray();
	options.digest_algorithm = 0;
	result = windows_sign_arguments(options);
	CHECK(result.arguments.size() == 9);
	CHECK(result.arguments.get(4) == "sha1");

	// An empty timestamp address is still passed on.
	options.timestamp = true;
	options.timestamp_url = "";
	result = windows_sign_arguments(options);
	CHECK(result.problem == WindowsSignProblem::NONE);
	CHECK(result.arguments.get(3) == "-ts");
	CHECK(result.arguments.get(4) == "");

	options.identity = "";
	CHECK(windows_sign_arguments(options).problem == WindowsSignProblem::NO_IDENTITY);
}

TEST_CASE("[WindowsExport] Signing arguments follow the signtool syntax") {
	WindowsSignOptions options;
	options.signtool_syntax = true;
	options.identity_type = 1;
	options.identity = "id.pfx";
	options.password = "pw";
	options.timestamp = true;
	options.timestamp_url = "http://ts";
	options.digest_algorithm = 0;
	options.description = "desc";
	options.path = "C:/app.exe";

	WindowsSignArguments result = windows_sign_arguments(options);
	REQUIRE(result.problem == WindowsSignProblem::NONE);
	CHECK(joined(result) == "sign|/f|id.pfx|/p|pw|/tr|http://ts|/td|sha1|/fd|sha1|/d|desc|C:/app.exe");

	// A certificate hash has no password, and the digest comes from the second algorithm.
	options.identity_type = 2;
	options.identity = "ab12";
	options.digest_algorithm = 1;
	result = windows_sign_arguments(options);
	CHECK(result.arguments.get(1) == "/sha1");
	CHECK(result.arguments.get(2) == "ab12");
	CHECK(result.arguments.get(3) == "/tr");

	// Automatic selection needs no identity.
	options.identity_type = 0;
	options.identity = "";
	result = windows_sign_arguments(options);
	CHECK(result.problem == WindowsSignProblem::NONE);
	CHECK(result.arguments.get(1) == "/a");

	options.identity_type = 1;
	CHECK(windows_sign_arguments(options).problem == WindowsSignProblem::NO_IDENTITY);
	options.identity_type = 7;
	CHECK(windows_sign_arguments(options).problem == WindowsSignProblem::INVALID_IDENTITY_TYPE);
	CHECK(windows_signed_copy_path("/a/b.exe") == "/a/b.exe_signed");
}

TEST_CASE("[WindowsExport] Companion libraries follow the template architecture") {
	WindowsLibrarySelection selection;
	Vector<WindowsLibraryCopy> copies = windows_companion_libraries("x86_64", selection);
	REQUIRE(copies.size() == 1);
	CHECK(copies[0].source == "accesskit.x86_64.dll");
	CHECK(copies[0].target == "accesskit.x86_64.dll");

	selection.angle = true;
	copies = windows_companion_libraries("arm64", selection);
	REQUIRE(copies.size() == 3);
	CHECK(copies[0].source == "libEGL.arm64.dll");
	CHECK(copies[0].target == "libEGL.dll");
	CHECK(copies[1].target == "libGLESv2.dll");

	selection.angle = false;
	selection.d3d12 = true;
	copies = windows_companion_libraries("x86_64", selection);
	REQUIRE(copies.size() == 4);
	CHECK(copies[1].source == "D3D12Core.x86_64.dll");
	CHECK(copies[1].target == "D3D12Core.dll");
	CHECK(copies[3].target == "WinPixEventRuntime.dll");

	selection.d3d12_in_architecture_folder = true;
	copies = windows_companion_libraries("x86_64", selection);
	CHECK(copies[1].target == "x86_64/D3D12Core.dll");
	CHECK(copies[2].target == "x86_64/d3d12SDKLayers.dll");
	// The Pix runtime stays beside the executable.
	CHECK(copies[3].target == "WinPixEventRuntime.dll");
}

TEST_CASE("[WindowsExport] Auto, Yes and No choose the libraries") {
	CHECK(windows_choice_includes(0, true));
	CHECK_FALSE(windows_choice_includes(0, false));
	CHECK(windows_choice_includes(1, false));
	CHECK_FALSE(windows_choice_includes(2, true));
}

TEST_CASE("[WindowsExport] Remote scripts fill their placeholders in order") {
	WindowsScriptValues values;
	values.temp_dir = "C:\\Temp\\x";
	values.archive_name = "pkg.zip";
	values.exe_name = "pkg.exe";
	values.command_arguments = "--path .";

	CHECK(windows_fill_script("'{temp_dir}\\{archive_name}' '{temp_dir}\\{exe_name}' {cmd_args} {unknown}", values) == "'C:\\Temp\\x\\pkg.zip' 'C:\\Temp\\x\\pkg.exe' --path . {unknown}");
	CHECK(windows_remote_script_command("C:\\Temp\\x", "pkg_start.ps1") == "powershell -file \"C:\\Temp\\x\\pkg_start.ps1\"");
	CHECK(windows_join_arguments(Vector<String>({ "--a", "b", "--c" })) == "--a b --c");
	CHECK(windows_join_arguments(Vector<String>()) == "");
}

TEST_CASE("[WindowsExport] A four part version has whole numbers and no minus sign") {
	CHECK(windows_is_four_part_version("1.2.3.4"));
	CHECK(windows_is_four_part_version("0.0.0.0"));
	CHECK_FALSE(windows_is_four_part_version("1.2.3"));
	CHECK_FALSE(windows_is_four_part_version("1.2.3.4.5"));
	CHECK_FALSE(windows_is_four_part_version("1.2.3.x"));
	CHECK_FALSE(windows_is_four_part_version("1.2.3.4-rc"));
	CHECK_FALSE(windows_is_four_part_version("-1.2.3.4"));
	CHECK_FALSE(windows_is_four_part_version(""));
}

} // namespace TestWindowsExport

#endif // TOOLS_ENABLED

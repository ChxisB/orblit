/**************************************************************************/
/*  pe_version_info.cpp                                                   */

#include "pe_version_info.h"

#include "pe_bytes.h"

namespace {

constexpr uint16_t TEXT_NODE = 1;
constexpr uint16_t BINARY_NODE = 0;
constexpr uint16_t FIXED_INFO_SIZE = 52;
constexpr uint32_t FIXED_INFO_SIGNATURE = 0xfeef04bd;
constexpr uint32_t FIXED_INFO_STRUCT_VERSION = 0x10000;
// The target is Windows NT, and the file is an application.
constexpr uint32_t FILE_OS_NT_WINDOWS32 = 0x4;
constexpr uint32_t FILE_TYPE_APPLICATION = 0x1;
// US English with the Unicode code page, as language and code page words.
constexpr uint32_t TRANSLATION_ENGLISH_UNICODE = 0x04b00409;

// Every node of the version tree starts with its length, value length and type, then its key.
// The length is only known at the end, so the first two bytes are patched by finish_node.
PeByteWriter begin_node(uint16_t in_value_length, uint16_t in_type, const String &in_key) {
	PeByteWriter node;
	node.u16(0).u16(in_value_length).u16(in_type).utf16_terminated(in_key).align4();
	return node;
}

Vector<uint8_t> finish_node(PeByteWriter &io_node) {
	io_node.patch_u16(0, io_node.size() & 0xffff);
	return io_node.data();
}

Vector<uint8_t> string_node(const PeVersionString &in_entry) {
	PeByteWriter node = begin_node(uint16_t(in_entry.value.length() + 1), TEXT_NODE, in_entry.key);
	node.utf16_terminated(in_entry.value);
	return finish_node(node);
}

Vector<uint8_t> string_file_info(const Vector<PeVersionString> &in_strings) {
	PeByteWriter table = begin_node(0, TEXT_NODE, "040904b0");
	for (const PeVersionString &entry : in_strings) {
		table.append(string_node(entry)).align4();
	}

	PeByteWriter info = begin_node(0, TEXT_NODE, "StringFileInfo");
	info.append(finish_node(table));
	return finish_node(info);
}

Vector<uint8_t> var_file_info() {
	PeByteWriter translation = begin_node(4, BINARY_NODE, "Translation");
	translation.u32(TRANSLATION_ENGLISH_UNICODE);

	PeByteWriter info = begin_node(0, TEXT_NODE, "VarFileInfo");
	info.append(finish_node(translation));
	return finish_node(info);
}

Vector<uint8_t> fixed_file_info(const Vector<PeVersionString> &in_strings) {
	PeFixedVersion file_version;
	PeFixedVersion product_version;
	for (const PeVersionString &entry : in_strings) {
		if (entry.key == "FileVersion") {
			file_version = pe_parse_version(entry.value);
		} else if (entry.key == "ProductVersion") {
			product_version = pe_parse_version(entry.value);
		}
	}

	PeByteWriter info;
	info.u32(FIXED_INFO_SIGNATURE).u32(FIXED_INFO_STRUCT_VERSION);
	info.u32(file_version.most_significant).u32(file_version.least_significant);
	info.u32(product_version.most_significant).u32(product_version.least_significant);
	// No flags are set, the file date is unused.
	info.u32(0).u32(0);
	info.u32(FILE_OS_NT_WINDOWS32).u32(FILE_TYPE_APPLICATION).u32(0);
	info.u32(0).u32(0);
	return info.data();
}

} // namespace

PeFixedVersion pe_parse_version(const String &in_text) {
	Vector<String> parts = in_text.split(".");
	while (parts.size() < 4) {
		parts.push_back("0");
	}
	const auto pack = [](int64_t in_high, int64_t in_low) {
		return uint32_t(in_high << 16 | (in_low & 0xffff));
	};

	PeFixedVersion version;
	version.most_significant = pack(parts[0].to_int(), parts[1].to_int());
	version.least_significant = pack(parts[2].to_int(), parts[3].to_int());
	return version;
}

Vector<uint8_t> pe_build_version_info(const Vector<PeVersionString> &in_strings) {
	PeByteWriter root = begin_node(FIXED_INFO_SIZE, BINARY_NODE, "VS_VERSION_INFO");
	root.append(fixed_file_info(in_strings));
	root.append(string_file_info(in_strings)).align4();
	root.append(var_file_info());
	return finish_node(root);
}

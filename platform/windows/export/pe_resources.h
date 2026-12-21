/**************************************************************************/
/*  pe_resources.h                                                        */

#pragma once

#include "pe_icon_group.h"
#include "pe_version_info.h"

// Everything that the .rsrc section of an exported executable holds.
struct PeResourceContent {
	PeIconSet icons;
	Vector<PeVersionString> version_strings;
	String manifest;
};

// The application manifest of an exported Windows executable.
[[nodiscard]] String pe_default_manifest();

// Lays out the resource directory tree and the data it points to. in_virtual_address is
// where the section is mapped, because data entries hold addresses and not file offsets.
// The result is a multiple of 4 bytes long.
[[nodiscard]] Vector<uint8_t> pe_build_resource_section(uint32_t in_virtual_address, const PeResourceContent &in_content);

// Where each directory of the tree starts inside the section. The directories come in a fixed
// order: the root, the icon list, one language directory per icon, then the group icon,
// version and manifest chains of a name or id directory and a language directory each.
class PeResourceMap {
	Vector<uint32_t> offsets;
	uint32_t icon_total = 0;

public:
	explicit PeResourceMap(uint32_t in_icon_count);

	static constexpr uint32_t DIRECTORY_SIZE = 16;
	static constexpr uint32_t ENTRY_SIZE = 8;
	static constexpr uint32_t DATA_ENTRY_SIZE = 16;
	static constexpr uint32_t NAME_STRING_SIZE = 12;

	[[nodiscard]] uint32_t root() const { return offsets[0]; }
	[[nodiscard]] uint32_t icon_list() const { return offsets[1]; }
	[[nodiscard]] uint32_t icon_language(uint32_t in_icon) const { return offsets[2 + in_icon]; }
	[[nodiscard]] uint32_t group_icon() const { return offsets[2 + icon_total]; }
	[[nodiscard]] uint32_t group_icon_language() const { return offsets[3 + icon_total]; }
	[[nodiscard]] uint32_t version() const { return offsets[4 + icon_total]; }
	[[nodiscard]] uint32_t version_language() const { return offsets[5 + icon_total]; }
	[[nodiscard]] uint32_t manifest() const { return offsets[6 + icon_total]; }
	[[nodiscard]] uint32_t manifest_language() const { return offsets[7 + icon_total]; }

	// All directories and their entries.
	[[nodiscard]] uint32_t tables_size() const { return offsets[offsets.size() - 1]; }
	// The data entries sit after the tables and the 12 bytes of the name string.
	[[nodiscard]] uint32_t data_entry(uint32_t in_index) const { return tables_size() + NAME_STRING_SIZE + in_index * DATA_ENTRY_SIZE; }
};

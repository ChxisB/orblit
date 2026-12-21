/**************************************************************************/
/*  pe_rewriter.h                                                         */

#pragma once

#include "pe_image.h"
#include "pe_resources.h"

// Swaps the .rsrc section of a PE executable and fixes the headers that depend on its size.
class PeResourceRewriter {
	Ref<FileAccess> file;
	String path;
	Vector<PeSection> sections;
	int resource_index = -1;
	int relocation_index = -1;

	void locate_sections();
	[[nodiscard]] Vector<Vector<uint8_t>> read_moved_sections() const;
	[[nodiscard]] Vector<uint8_t> read_footer(uint32_t in_footer_size) const;
	[[nodiscard]] Error patch_headers(uint32_t in_signature, const PeSectionShift &in_shift, uint32_t in_old_raw_size) const;
	void patch_section_table(uint32_t in_optional_header, bool in_pe32_plus) const;
	void store_sections(const Vector<uint8_t> &in_resources, const Vector<Vector<uint8_t>> &in_moved, const Vector<uint8_t> &in_footer) const;

public:
	// Opens the executable and checks that it has the .rsrc and .reloc sections.
	[[nodiscard]] Error open(const String &in_path);
	[[nodiscard]] Error replace_resources(const PeResourceContent &in_content);
};

/**************************************************************************/
/*  pe_fixups.h                                                           */

#pragma once

#include "core/string/ustring.h"

enum class PeFixupStatus {
	OK,
	CANNOT_OPEN,
	BAD_HEADER,
	NO_STRING_TABLE,
	OUT_OF_MEMORY,
	SECTION_MISSING,
};

// Points the "pck" section of an executable at the data embedded in the file.
// The template must already hold a "pck" section that the new row replaces.
[[nodiscard]] PeFixupStatus pe_embed_pck_section(const String &in_path, int64_t in_start, int64_t in_size);

// Rewrites the ".gnu_debuglink" section so that it names in_symbol_file.
[[nodiscard]] PeFixupStatus pe_point_debug_link(const String &in_path, const String &in_symbol_file);

/**************************************************************************/
/*  pe_version_info.h                                                     */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

struct PeVersionString {
	String key;
	String value;
};

struct PeFixedVersion {
	uint32_t most_significant = 0;
	uint32_t least_significant = 0;
};

// Reads "a.b.c.d". Missing parts count as 0, and each part keeps its low 16 bits.
[[nodiscard]] PeFixedVersion pe_parse_version(const String &in_text);

// The VS_VERSION_INFO resource. "FileVersion" and "ProductVersion" also fill the fixed numbers.
[[nodiscard]] Vector<uint8_t> pe_build_version_info(const Vector<PeVersionString> &in_strings);

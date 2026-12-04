/**************************************************************************/
/*  android_arsc.h                                                        */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

enum class AndroidArscStatus {
	OK,
	TRUNCATED,
};

// Decodes one pool entry that starts at in_offset. Returns false when the entry
// reaches past the end of the buffer.
[[nodiscard]] bool android_arsc_read_string(const Vector<uint8_t> &in_bytes, uint32_t in_offset, bool in_utf8, String &out_text);

// Reads the strings of the first string pool of a compiled resource table.
[[nodiscard]] AndroidArscStatus android_arsc_read_strings(const Vector<uint8_t> &in_table, Vector<String> &out_strings);

// Stores the strings back as a UTF-16 pool and keeps the rest of the table.
[[nodiscard]] AndroidArscStatus android_arsc_replace_strings(Vector<uint8_t> &io_table, const Vector<String> &in_strings);

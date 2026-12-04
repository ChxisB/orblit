/**************************************************************************/
/*  windows_version_text.cpp                                              */

#include "windows_version_text.h"

#include "core/variant/variant.h"

bool windows_is_four_part_version(const String &in_text) {
	if (in_text.contains_char('-')) {
		return false;
	}
	const PackedStringArray parts = in_text.split(".", false);
	if (parts.size() != 4) {
		return false;
	}
	for (const String &part : parts) {
		if (!part.is_valid_int()) {
			return false;
		}
	}
	return true;
}

/**************************************************************************/
/*  text_resource_format.h                                                */

#pragma once

#include "core/io/resource_uid.h"
#include "core/string/ustring.h"

// Shared by the reader and the writer of `.oscn`, `.ores` and `.ograph` files.
namespace TextResourceFormat {

// Version 3 gave external and sub resources string ids, which older readers
// reject. Version 4 added base64 `PackedByteArray` and `PackedVector4Array`.
inline constexpr int VERSION = 4;
// A file that uses neither version 4 feature stays readable by version 3.
inline constexpr int COMPAT_VERSION = 3;

// The ` uid="uid://..."` attribute of a tag, or nothing for an invalid id.
[[nodiscard]] inline String uid_attribute(ResourceUID::ID in_uid) {
	if (in_uid == ResourceUID::INVALID_ID) {
		return String();
	}
	return " uid=\"" + ResourceUID::get_singleton()->id_to_text(in_uid) + "\"";
}

} // namespace TextResourceFormat

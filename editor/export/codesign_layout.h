/**************************************************************************/
/*  codesign_layout.h                                                     */

#pragma once

#include "core/string/ustring.h"

// Where a bundle folder keeps its parts.
struct CodeSignBundle {
	String info_plist; // Empty when the folder is not a bundle.
	String executable_dir;
	String resource_root; // The folder whose files are sealed.
	bool is_flat = false; // Info.plist at the top, as iOS has it.
};

[[nodiscard]] CodeSignBundle codesign_find_bundle(const String &in_folder);

/**************************************************************************/
/*  macos_debug_symbols.h                                                 */

#pragma once

#include "core/io/dir_access.h"
#include "editor/export/editor_export_platform.h"

// Where the template's debug symbols are and what the export calls them.
struct MacOSDebugSymbols {
	String dsym_path; // The .dSYM folder to write.
	String template_path; // The template zip, which the symbols sit beside.
	String app_name;
	bool debug = false;
};

// Copies <template>.dSYM, or unpacks <template>.dSYM.zip, under the app's name.
// `r_error` is left alone when the template has no symbols.
void macos_export_debug_symbols(EditorExportPlatform &in_platform, const Ref<DirAccess> &in_dir, const MacOSDebugSymbols &in_symbols, Error &r_error);

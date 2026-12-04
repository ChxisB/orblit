/**************************************************************************/
/*  windows_companion_libs.h                                              */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

// A library that ships beside the export template and is copied next to the exported executable.
struct WindowsLibraryCopy {
	// File name inside the template folder.
	String source;
	// Path relative to the folder of the exported executable.
	String target;
};

struct WindowsLibrarySelection {
	bool angle = false;
	bool d3d12 = false;
	// The Direct3D 12 runtime goes into a folder named after the architecture.
	bool d3d12_in_architecture_folder = false;
};

// The preset options "Auto", "Yes" and "No" are 0, 1 and 2. Auto decides by in_auto_result.
[[nodiscard]] bool windows_choice_includes(int in_choice, bool in_auto_result);

// Every library that may be copied, in copy order. The caller skips those missing from the template folder.
[[nodiscard]] Vector<WindowsLibraryCopy> windows_companion_libraries(const String &in_arch, const WindowsLibrarySelection &in_selection);

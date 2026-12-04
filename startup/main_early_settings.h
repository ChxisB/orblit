/**************************************************************************/
/*  main_early_settings.h                                                 */

#pragma once

#include "core/string/ustring.h"

#ifdef TOOLS_ENABLED

// The few editor settings the window needs before the EditorSettings class can run.
struct EarlyEditorSettings {
	// False when the settings file had no entry, or none was read.
	bool has_screen = false;
	int screen = 0;
	// Only the editor remembers its window between runs, and only when its screen is on automatic.
	bool restore_window_layout = true;
	int accessibility_mode = 0;
	bool expand_to_title = false;
	int display_scale = 0;
	float custom_scale = 1.0f;
	int tablet_driver = -1;
	// Set once the file was opened. A display driver is only picked from it then.
	bool file_read = false;
	bool prefer_wayland = false;
};

struct EarlySettingsRequest {
	bool editor = false;
	bool project_manager = false;
	// A display driver named on the command line leaves nothing to look up.
	bool display_driver_given = false;
};

// Reads the settings file directly. FAILED means the config folder is missing.
[[nodiscard]] Error read_early_editor_settings(const EarlySettingsRequest &in_request, EarlyEditorSettings &out_settings);

#endif // TOOLS_ENABLED

/**************************************************************************/
/*  android_keystore.h                                                    */

#pragma once

#include "core/string/ustring.h"
#include "editor/export/editor_export_preset.h"

struct AndroidKeystore {
	String path;
	String user;
	String password;

	[[nodiscard]] bool is_complete() const { return !path.is_empty() && !user.is_empty() && !password.is_empty(); }
	[[nodiscard]] bool is_partial() const { return !is_complete() && !(path.is_empty() && user.is_empty() && password.is_empty()); }
};

// The keystore that the preset names, or that an environment variable overrides.
// Nothing here looks at the editor settings.
[[nodiscard]] AndroidKeystore android_preset_keystore(const Ref<EditorExportPreset> &in_preset, bool in_debug);

// The keystore that signs a package. A debug build falls back to the editor settings
// when the preset has no debug keystore path.
[[nodiscard]] AndroidKeystore android_signing_keystore(const Ref<EditorExportPreset> &in_preset, bool in_debug);

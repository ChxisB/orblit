/**************************************************************************/
/*  macos_localized_strings.h                                             */

#pragma once

#include "core/containers/pair.h"
#include "core/containers/vector.h"
#include "core/io/dir_access.h"
#include "editor/export/editor_export_preset.h"

// The usage descriptions the preset fills in, as Info.plist keys and texts.
[[nodiscard]] Vector<Pair<String, String>> macos_usage_descriptions(const Ref<EditorExportPreset> &in_preset);

// Writes InfoPlist.strings for English and every other locale the project
// translates. Writes nothing for a project without translations.
void macos_write_localized_strings(const Ref<EditorExportPreset> &in_preset, const Ref<DirAccess> &in_dir, const String &in_app_path);

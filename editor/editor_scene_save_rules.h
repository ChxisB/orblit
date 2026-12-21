/**************************************************************************/
/*  editor_scene_save_rules.h                                             */

#pragma once

#include "core/containers/list.h"
#include "core/string/ustring.h"

// Rules for the texts and file names of the scene save dialogs. Nothing here reads the editor.
namespace EditorSceneSaveRules {

// A scene that has a path keeps its folder and takes the name of its root node. Its extension stays when the
// saver knows it, and otherwise becomes the first extension the saver offers. A scene without a path takes the
// first extension in lower case. The result is empty when there is nothing to suggest.
[[nodiscard]] String get_suggested_path(const String &in_scene_path, const String &in_root_name, const List<String> &in_extensions);

// "5 seconds ago" under two minutes, minutes under two hours, hours after that.
[[nodiscard]] String describe_elapsed_seconds(uint64_t in_seconds);

// The unsaved changes message of a scene. A scene opened after its file was last written counts the time from
// the opening, so a project reopened days later does not read "modified 70 hours ago".
[[nodiscard]] String describe_unsaved_scene(const String &in_scene_path, uint64_t in_seconds_since_change, bool in_opened_after_save);

} //namespace EditorSceneSaveRules

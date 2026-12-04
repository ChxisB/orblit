/**************************************************************************/
/*  feature_profile_rules.h                                               */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

// What the feature profile dialog decides without a widget, so tests can ask it directly.
namespace FeatureProfileRules {

// The file that stores a profile, without its folder.
[[nodiscard]] String get_file_name(const String &in_profile_name);
[[nodiscard]] bool is_valid_profile_name(const String &in_name);
// The sorted names of the profiles among the files of the profile folder.
[[nodiscard]] Vector<String> get_profile_names(const Vector<String> &in_files);
// The untranslated note after a class name in the tree. Empty when nothing is off.
[[nodiscard]] String get_class_note(bool in_editor_disabled, bool in_properties_disabled);

} // namespace FeatureProfileRules

/**************************************************************************/
/*  feature_profile_rules.cpp                                             */

#include "feature_profile_rules.h"

namespace FeatureProfileRules {

String get_file_name(const String &in_profile_name) {
	return in_profile_name + ".profile";
}

bool is_valid_profile_name(const String &in_name) {
	// A dot would be read back as the start of the extension.
	return in_name.is_valid_filename() && !in_name.contains_char('.');
}

Vector<String> get_profile_names(const Vector<String> &in_files) {
	Vector<String> names;
	for (const String &file : in_files) {
		const int extension = file.rfind(".profile");
		if (extension != -1) {
			names.push_back(file.substr(0, extension));
		}
	}
	names.sort();
	return names;
}

String get_class_note(bool in_editor_disabled, bool in_properties_disabled) {
	if (in_editor_disabled && in_properties_disabled) {
		return TTRC("(Editor Disabled, Properties Disabled)");
	}
	if (in_properties_disabled) {
		return TTRC("(Properties Disabled)");
	}
	return in_editor_disabled ? String(TTRC("(Editor Disabled)")) : String();
}

} // namespace FeatureProfileRules

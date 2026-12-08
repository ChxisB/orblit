/**************************************************************************/
/*  project_manager_rules.cpp                                             */

#include "editor/project_manager/project_manager_rules.h"

#include "core/version.h"
#include "editor/project_manager/project_list.h"

namespace ProjectManagerRules {

String get_tag_name_problem(const String &in_name) {
	if (in_name.strip_edges().is_empty()) {
		return TTRC("Tag name can't be empty.");
	}
	if (in_name.begins_with("_") || in_name.ends_with("_")) {
		return TTRC("Tag name can't begin or end with underscore.");
	}
	// Spaces count as underscores, as to_tag() turns one into the other.
	if (in_name.replace_char(' ', '_').contains("__")) {
		return TTRC("Tag name can't contain consecutive underscores or spaces.");
	}
	const PackedStringArray forbidden = { "/", "\\", "-" };
	for (const String &character : forbidden) {
		if (in_name.contains(character)) {
			return vformat(TTR("These characters are not allowed in tags: %s."), String(" ").join(forbidden));
		}
	}
	return String();
}

String to_tag(const String &in_typed) {
	return in_typed.strip_edges().to_lower().replace_char(' ', '_');
}

FeatureWarning describe_features(const PackedStringArray &in_features) {
	FeatureWarning warning;
	PackedStringArray unsupported;
	for (const String &feature : in_features) {
		if (feature == "Double Precision") {
			warning.offer_backup = true;
			warning.text += TTR("Warning: This project uses double precision floats, but this version of\nOrblit uses single precision floats. Opening this project may cause data loss.\n\n");
		} else if (ProjectList::project_feature_looks_like_version(feature)) {
			warning.offer_backup = true;
			warning.names_version = true;
			warning.text += vformat(TTR("Warning: This project was last edited in Orblit %s. Opening will change it to Orblit %s.\n\n"), Variant(feature), Variant(ORBLIT_VERSION_BRANCH));
		} else {
			unsupported.push_back(feature);
		}
	}
	if (!unsupported.is_empty()) {
		warning.text += vformat(TTR("Warning: This project uses the following features not supported by this build of Orblit:\n\n%s\n\n"), String(", ").join(unsupported));
	}
	warning.text += TTR("Open anyway? Project will be modified.");
	return warning;
}

String describe_recovery_mode(bool in_after_crash) {
	String details;
	if (in_after_crash) {
		details = TTR("It looks like Orblit crashed when opening this project the last time. If you're having problems editing this project, you can try to open it in Recovery Mode.") + String::utf8("\n\n");
	}
	details += TTR("Recovery Mode is a special mode that may help to recover projects that crash the engine during initialization. This mode temporarily disables the following features:") + "\n";
	const String disabled[] = { TTR("Tool scripts"), TTR("Editor plugins"), TTR("NativeExtension addons"), TTR("Automatic scene restoring") };
	for (const String &feature : disabled) {
		details += String::utf8("\n•  ") + feature;
	}
	details += String::utf8("\n\n") + TTR("This mode is intended only for basic editing to troubleshoot such issues, and therefore it will not be possible to run the project during this mode. It is also a good idea to make a backup of your project before proceeding.");
	details += String::utf8("\n\n") + TTR("Edit the project in Recovery Mode?");
	return details;
}

} // namespace ProjectManagerRules

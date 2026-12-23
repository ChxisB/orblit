/**************************************************************************/
/*  export_preset_rules.cpp                                               */

#include "export_preset_rules.h"

namespace export_preset_rules {

String numbered_name(const String &in_base, const Vector<String> &in_taken) {
	String candidate = in_base;
	for (int number = 2; in_taken.has(candidate); number++) {
		candidate = in_base + " " + itos(number);
	}
	return candidate;
}

String copied_name(const String &in_name, const Vector<String> &in_taken) {
	String candidate = in_name + " (copy)";
	while (in_taken.has(candidate)) {
		candidate += " (copy)";
	}
	return candidate;
}

int selection_after_delete(int in_deleted, int in_count_before) {
	if (in_deleted > 0 || in_count_before == 1) {
		return in_deleted - 1;
	}
	return 0;
}

int move_destination(int in_from, int in_before) {
	return in_before > in_from ? in_before - 1 : in_before;
}

String bulleted(const String &in_lines) {
	Vector<String> items;
	for (const String &line : in_lines.split("\n", false)) {
		items.push_back(" - " + line);
	}
	return String("\n").join(items);
}

bool is_valid_encryption_key(const String &in_key) {
	// 256 bits written as hexadecimal digits.
	return in_key.length() == 64 && in_key.is_valid_hex_number(false);
}

String keep_listed_extension(const String &in_path, const List<String> &in_extensions) {
	if (in_extensions.is_empty() || in_extensions.find(in_path.get_extension()) != nullptr) {
		return in_path;
	}
	return in_path.get_basename() + "." + in_extensions.front()->get();
}

String default_file_name(const String &in_stem, const List<String> &in_extensions) {
	if (in_extensions.is_empty()) {
		return in_stem;
	}
	return in_stem + "." + in_extensions.front()->get();
}

RBSet<String> collect_features(const List<String> &in_platform_features, const String &in_custom) {
	RBSet<String> features;
	for (const String &feature : in_platform_features) {
		features.insert(feature);
	}
	for (const String &written : in_custom.split(",")) {
		const String feature = written.strip_edges();
		if (!feature.is_empty()) {
			features.insert(feature);
		}
	}
#ifdef REAL_T_IS_DOUBLE
	features.insert("double");
#else
	features.insert("single");
#endif // REAL_T_IS_DOUBLE
	return features;
}

String joined_features(const RBSet<String> &in_features) {
	Vector<String> names;
	for (const String &feature : in_features) {
		names.push_back(feature);
	}
	return String(", ").join(names);
}

bool lists_resource_type(const String &in_type, bool in_scenes_only) {
	if (in_type == "TextFile" || in_type == "OtherFile") {
		return false;
	}
	return !in_scenes_only || in_type == "Prefab";
}

} // namespace export_preset_rules

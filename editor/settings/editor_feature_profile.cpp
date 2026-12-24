/**************************************************************************/
/*  editor_feature_profile.cpp                                            */

#include "editor_feature_profile.h"

#include "core/io/json.h"
#include "core/object/class_registry.h"

#include <iterator>

namespace {

struct FeatureProfileText {
	const char *identifier; // How the feature is written in a profile file.
	const char *name;
	const char *description;
};

// One row for each EditorFeatureProfile::Feature, in the order of the enum.
constexpr FeatureProfileText feature_profile_texts[] = {
	{ "3d", TTRC("3D Editor"), TTRC("Allows to view and edit 3D scenes.") },
	{ "script", TTRC("Script Editor"), TTRC("Allows to edit scripts using the integrated script editor.") },
	{ "asset_lib", TTRC("Asset Store"), TTRC("Provides built-in access to the Asset Store.") },
	{ "scene_tree", TTRC("Scene Tree Editing"), TTRC("Allows editing the node hierarchy in the Scene dock.") },
	{ "filesystem_dock", TTRC("FileSystem Dock"), TTRC("Allows to browse the local file system via a dedicated dock.") },
	{ "import_dock", TTRC("Import Dock"), TTRC("Allows to configure import settings for individual assets. Requires the FileSystem dock to function.") },
	{ "history_dock", TTRC("History Dock"), TTRC("Provides an overview of the editor's and each scene's undo history.") },
	{ "game", TTRC("Game View"), TTRC("Provides tools for selecting and debugging nodes at runtime.") },
	{ "signals_dock", TTRC("Signals Dock"), TTRC("Allows to work with signals of the node selected in the Scene dock.") },
	{ "groups_dock", TTRC("Groups Dock"), TTRC("Allows to manage groups of the node selected in the Scene dock.") },
};
static_assert(std::size(feature_profile_texts) == EditorFeatureProfile::FEATURE_MAX);

void set_profile_membership(HashSet<StringName> &r_set, const StringName &in_name, bool in_present) {
	if (in_present) {
		r_set.insert(in_name);
	} else {
		r_set.erase(in_name);
	}
}

// A class counts as listed when it is, or when any class it inherits is.
bool lists_class_or_ancestor(const HashSet<StringName> &in_set, StringName in_class) {
	while (in_class != StringName()) {
		if (in_set.has(in_class)) {
			return true;
		}
		in_class = ClassRegistry::get_parent_class_nocheck(in_class);
	}
	return false;
}

// Sorted, so saving a profile twice writes the same text.
Array to_sorted_profile_names(const HashSet<StringName> &in_set) {
	Array names;
	for (const StringName &name : in_set) {
		names.push_back(String(name));
	}
	names.sort();
	return names;
}

// A file without the key empties the set.
void read_profile_names(const Dictionary &in_data, const String &in_key, HashSet<StringName> &r_set) {
	r_set.clear();
	const Array names = in_data.get(in_key, Array());
	for (const Variant &name : names) {
		r_set.insert(name);
	}
}

} // namespace

void EditorFeatureProfile::set_disable_class(const StringName &in_class, bool in_disabled) {
	set_profile_membership(disabled_classes, in_class, in_disabled);
}

bool EditorFeatureProfile::is_class_disabled(const StringName &in_class) const {
	return lists_class_or_ancestor(disabled_classes, in_class);
}

void EditorFeatureProfile::set_disable_class_editor(const StringName &in_class, bool in_disabled) {
	set_profile_membership(disabled_editors, in_class, in_disabled);
}

bool EditorFeatureProfile::is_class_editor_disabled(const StringName &in_class) const {
	return lists_class_or_ancestor(disabled_editors, in_class);
}

void EditorFeatureProfile::set_disable_class_property(const StringName &in_class, const StringName &in_property, bool in_disabled) {
	if (in_disabled) {
		disabled_properties[in_class].insert(in_property);
		return;
	}
	RETURN_IF(!disabled_properties.has(in_class));
	disabled_properties[in_class].erase(in_property);
	// A class with nothing off must not stay listed, or it keeps its note in the tree.
	if (disabled_properties[in_class].is_empty()) {
		disabled_properties.erase(in_class);
	}
}

bool EditorFeatureProfile::is_class_property_disabled(const StringName &in_class, const StringName &in_property) const {
	const HashSet<StringName> *properties = disabled_properties.getptr(in_class);
	return properties && properties->has(in_property);
}

bool EditorFeatureProfile::has_class_properties_disabled(const StringName &in_class) const {
	return disabled_properties.has(in_class);
}

void EditorFeatureProfile::set_item_collapsed(const StringName &in_class, bool in_collapsed) {
	set_profile_membership(collapsed_classes, in_class, in_collapsed);
}

bool EditorFeatureProfile::is_item_collapsed(const StringName &in_class) const {
	return collapsed_classes.has(in_class);
}

void EditorFeatureProfile::set_disable_feature(Feature in_feature, bool in_disable) {
	RETURN_IF_BAD_INDEX(in_feature, FEATURE_MAX);
	features_disabled[in_feature] = in_disable;
}

bool EditorFeatureProfile::is_feature_disabled(Feature in_feature) const {
	RETURN_VALUE_IF_BAD_INDEX(in_feature, FEATURE_MAX, false);
	return features_disabled[in_feature];
}

String EditorFeatureProfile::get_feature_name(Feature in_feature) {
	RETURN_VALUE_IF_BAD_INDEX(in_feature, FEATURE_MAX, String());
	return feature_profile_texts[in_feature].name;
}

String EditorFeatureProfile::get_feature_description(Feature in_feature) {
	RETURN_VALUE_IF_BAD_INDEX(in_feature, FEATURE_MAX, String());
	return feature_profile_texts[in_feature].description;
}

Error EditorFeatureProfile::save_to_file(const String &in_path) {
	Array properties;
	for (const KeyValue<StringName, HashSet<StringName>> &entry : disabled_properties) {
		for (const StringName &property : entry.value) {
			properties.push_back(String(entry.key) + ":" + String(property));
		}
	}
	Array features;
	for (int i = 0; i < FEATURE_MAX; i++) {
		if (features_disabled[i]) {
			features.push_back(feature_profile_texts[i].identifier);
		}
	}

	Dictionary data;
	data["type"] = "feature_profile";
	data["disabled_classes"] = to_sorted_profile_names(disabled_classes);
	data["disabled_editors"] = to_sorted_profile_names(disabled_editors);
	data["disabled_properties"] = properties;
	data["disabled_features"] = features;

	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::WRITE);
	RETURN_VALUE_IF_MSG(f.is_null(), ERR_CANT_CREATE, "Cannot create file '" + in_path + "'.");
	f->store_string(JSON::stringify(data, "\t"));
	return OK;
}

Error EditorFeatureProfile::load_from_file(const String &in_path) {
	Error err;
	const String text = FileAccess::get_file_as_string(in_path, &err);
	if (err != OK) {
		return err;
	}

	JSON json;
	if (json.parse(text) != OK) {
		PRINT_ERROR("Error parsing '" + in_path + "' on line " + itos(json.get_error_line()) + ": " + json.get_error_message());
		return ERR_PARSE_ERROR;
	}

	const Dictionary data = json.get_data();
	if (!data.has("type") || String(data["type"]) != "feature_profile") {
		PRINT_ERROR("Error parsing '" + in_path + "', it's not a feature profile.");
		return ERR_PARSE_ERROR;
	}

	read_profile_names(data, "disabled_classes", disabled_classes);
	read_profile_names(data, "disabled_editors", disabled_editors);

	disabled_properties.clear();
	const Array properties = data.get("disabled_properties", Array());
	for (const Variant &entry : properties) {
		const String pair = entry; // "Class:property".
		set_disable_class_property(pair.get_slicec(':', 0), pair.get_slicec(':', 1), true);
	}

	// Unlike the lists above, the features stay as they are when the file has no key for them.
	if (data.has("disabled_features")) {
		const Array features = data["disabled_features"];
		for (int i = 0; i < FEATURE_MAX; i++) {
			features_disabled[i] = features.has(String(feature_profile_texts[i].identifier));
		}
	}
	return OK;
}

void EditorFeatureProfile::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_disable_class", "class_name", "disable"), &EditorFeatureProfile::set_disable_class);
	ClassRegistry::bind_method(D_METHOD("is_class_disabled", "class_name"), &EditorFeatureProfile::is_class_disabled);

	ClassRegistry::bind_method(D_METHOD("set_disable_class_editor", "class_name", "disable"), &EditorFeatureProfile::set_disable_class_editor);
	ClassRegistry::bind_method(D_METHOD("is_class_editor_disabled", "class_name"), &EditorFeatureProfile::is_class_editor_disabled);

	ClassRegistry::bind_method(D_METHOD("set_disable_class_property", "class_name", "property", "disable"), &EditorFeatureProfile::set_disable_class_property);
	ClassRegistry::bind_method(D_METHOD("is_class_property_disabled", "class_name", "property"), &EditorFeatureProfile::is_class_property_disabled);

	ClassRegistry::bind_method(D_METHOD("set_disable_feature", "feature", "disable"), &EditorFeatureProfile::set_disable_feature);
	ClassRegistry::bind_method(D_METHOD("is_feature_disabled", "feature"), &EditorFeatureProfile::is_feature_disabled);

	ClassRegistry::bind_method(D_METHOD("get_feature_name", "feature"), &EditorFeatureProfile::_get_feature_name);

	ClassRegistry::bind_method(D_METHOD("save_to_file", "path"), &EditorFeatureProfile::save_to_file);
	ClassRegistry::bind_method(D_METHOD("load_from_file", "path"), &EditorFeatureProfile::load_from_file);

	BIND_ENUM_VALUE(FEATURE_3D);
	BIND_ENUM_VALUE(FEATURE_SCRIPT);
	BIND_ENUM_VALUE(FEATURE_ASSET_LIB);
	BIND_ENUM_VALUE(FEATURE_SCENE_TREE);
	BIND_ENUM_VALUE(FEATURE_FILESYSTEM_DOCK);
	BIND_ENUM_VALUE(FEATURE_IMPORT_DOCK);
	BIND_ENUM_VALUE(FEATURE_HISTORY_DOCK);
	BIND_ENUM_VALUE(FEATURE_GAME);
	BIND_ENUM_VALUE(FEATURE_SIGNALS_DOCK);
	BIND_ENUM_VALUE(FEATURE_GROUPS_DOCK);
	BIND_ENUM_VALUE(FEATURE_MAX);
}

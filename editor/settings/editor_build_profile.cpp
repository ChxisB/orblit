/**************************************************************************/
/*  editor_build_profile.cpp                                              */

#include "editor_build_profile.h"

#include "core/io/json.h"
#include "core/object/class_registry.h"

namespace {

void set_membership(HashSet<StringName> &r_set, const StringName &in_name, bool in_member) {
	if (in_member) {
		r_set.insert(in_name);
		return;
	}
	r_set.erase(in_name);
}

} // namespace

void EditorBuildProfile::set_disable_class(const StringName &in_class, bool in_disabled) {
	set_membership(disabled_classes, in_class, in_disabled);
}

void EditorBuildProfile::set_item_collapsed(const StringName &in_class, bool in_collapsed) {
	set_membership(collapsed_classes, in_class, in_collapsed);
}

bool EditorBuildProfile::is_class_disabled(const StringName &in_class) const {
	for (StringName name = in_class; name != StringName(); name = ClassRegistry::get_parent_class_nocheck(name)) {
		if (disabled_classes.has(name)) {
			return true;
		}
	}
	return false;
}

void EditorBuildProfile::clear_disabled_classes() {
	disabled_classes.clear();
	collapsed_classes.clear();
}

void EditorBuildProfile::set_disable_build_option(BuildOption in_build_option, bool in_disable) {
	RETURN_IF_BAD_INDEX(in_build_option, BUILD_OPTION_MAX);
	build_options_disabled[in_build_option] = in_disable;
}

bool EditorBuildProfile::is_build_option_disabled(BuildOption in_build_option) const {
	RETURN_VALUE_IF_BAD_INDEX(in_build_option, BUILD_OPTION_MAX, false);
	return build_options_disabled[in_build_option];
}

void EditorBuildProfile::reset_build_options() {
	for (int option = 0; option < BUILD_OPTION_MAX; option++) {
		build_options_disabled[option] = _is_disabled_by_default(option);
	}
}

Dictionary EditorBuildProfile::_get_changed_build_options() const {
	Dictionary changed;
	for (int option = 0; option < BUILD_OPTION_MAX; option++) {
		const bool disabled = build_options_disabled[option];
		if (disabled == _is_disabled_by_default(option)) {
			continue;
		}
		// The file holds what the build system is told, not whether the option is off.
		const bool off_value = get_build_option_disable_value(BuildOption(option));
		changed[get_build_option_identifier(BuildOption(option))] = disabled ? off_value : !off_value;
	}
	return changed;
}

Error EditorBuildProfile::save_to_file(const String &in_path) {
	Array class_names;
	for (const StringName &name : disabled_classes) {
		class_names.push_back(String(name));
	}
	class_names.sort();

	Dictionary data;
	data["type"] = "build_profile";
	data["disabled_classes"] = class_names;
	data["disabled_build_options"] = _get_changed_build_options();
	if (!force_detect_classes.is_empty()) {
		data["force_detect_classes"] = force_detect_classes;
	}

	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::WRITE);
	RETURN_VALUE_IF_MSG(f.is_null(), ERR_CANT_CREATE, "Cannot create file '" + in_path + "'.");
	f->store_string(JSON::stringify(data, "\t"));
	return OK;
}

Error EditorBuildProfile::load_from_file(const String &in_path) {
	Error read_error;
	const String text = FileAccess::get_file_as_string(in_path, &read_error);
	if (read_error != OK) {
		return read_error;
	}

	JSON json;
	if (json.parse(text) != OK) {
		PRINT_ERROR("Error parsing '" + in_path + "' on line " + itos(json.get_error_line()) + ": " + json.get_error_message());
		return ERR_PARSE_ERROR;
	}
	const Dictionary data = json.get_data();
	if (!data.has("type") || String(data["type"]) != "build_profile") {
		PRINT_ERROR("Error parsing '" + in_path + "', it's not a build profile.");
		return ERR_PARSE_ERROR;
	}

	disabled_classes.clear();
	const Array class_names = data.get("disabled_classes", Array());
	for (const Variant &name : class_names) {
		disabled_classes.insert(name);
	}

	// The file lists only the options that are not at their default.
	reset_build_options();
	const Dictionary changed = data.get("disabled_build_options", Dictionary());
	for (const KeyValue<Variant, Variant> &entry : changed) {
		const BuildOption option = _find_build_option(entry.key);
		if (option != BUILD_OPTION_MAX) {
			build_options_disabled[option] = !_is_disabled_by_default(option);
		}
	}

	force_detect_classes = data.get("force_detect_classes", force_detect_classes);
	return OK;
}

void EditorBuildProfile::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_disable_class", "class_name", "disable"), &EditorBuildProfile::set_disable_class);
	ClassRegistry::bind_method(D_METHOD("is_class_disabled", "class_name"), &EditorBuildProfile::is_class_disabled);

	ClassRegistry::bind_method(D_METHOD("set_disable_build_option", "build_option", "disable"), &EditorBuildProfile::set_disable_build_option);
	ClassRegistry::bind_method(D_METHOD("is_build_option_disabled", "build_option"), &EditorBuildProfile::is_build_option_disabled);

	ClassRegistry::bind_method(D_METHOD("get_build_option_name", "build_option"), &EditorBuildProfile::_get_build_option_name);

	ClassRegistry::bind_method(D_METHOD("save_to_file", "path"), &EditorBuildProfile::save_to_file);
	ClassRegistry::bind_method(D_METHOD("load_from_file", "path"), &EditorBuildProfile::load_from_file);

	BIND_ENUM_VALUE(BUILD_OPTION_PLANAR);
	BIND_ENUM_VALUE(BUILD_OPTION_SPATIAL);
	BIND_ENUM_VALUE(BUILD_OPTION_NAVIGATION_PLANAR);
	BIND_ENUM_VALUE(BUILD_OPTION_NAVIGATION_SPATIAL);
	BIND_ENUM_VALUE(BUILD_OPTION_XR);
	BIND_ENUM_VALUE(BUILD_OPTION_OPENXR);
	BIND_ENUM_VALUE(BUILD_OPTION_WAYLAND);
	BIND_ENUM_VALUE(BUILD_OPTION_X11);
	BIND_ENUM_VALUE(BUILD_OPTION_RENDERING_DEVICE);
	BIND_ENUM_VALUE(BUILD_OPTION_FORWARD_RENDERER);
	BIND_ENUM_VALUE(BUILD_OPTION_MOBILE_RENDERER);
	BIND_ENUM_VALUE(BUILD_OPTION_VULKAN);
	BIND_ENUM_VALUE(BUILD_OPTION_D3D12);
	BIND_ENUM_VALUE(BUILD_OPTION_METAL);
	BIND_ENUM_VALUE(BUILD_OPTION_OPENGL);
	BIND_ENUM_VALUE(BUILD_OPTION_PHYSICS_PLANAR);
	BIND_ENUM_VALUE(BUILD_OPTION_PHYSICS_ORBLIT_PLANAR);
	BIND_ENUM_VALUE(BUILD_OPTION_PHYSICS_SPATIAL);
	BIND_ENUM_VALUE(BUILD_OPTION_PHYSICS_ORBLIT_SPATIAL);
	BIND_ENUM_VALUE(BUILD_OPTION_PHYSICS_JOLT);
	BIND_ENUM_VALUE(BUILD_OPTION_TEXT_SYSTEM_FALLBACK);
	BIND_ENUM_VALUE(BUILD_OPTION_TEXT_SYSTEM_ADVANCED);
	BIND_ENUM_VALUE(BUILD_OPTION_DYNAMIC_FONTS);
	BIND_ENUM_VALUE(BUILD_OPTION_WOFF2_FONTS);
	BIND_ENUM_VALUE(BUILD_OPTION_GRAPHITE_FONTS);
	BIND_ENUM_VALUE(BUILD_OPTION_MSDFGEN);
	BIND_ENUM_VALUE(BUILD_OPTION_MAX);

	BIND_ENUM_VALUE(BUILD_OPTION_CATEGORY_GENERAL);
	BIND_ENUM_VALUE(BUILD_OPTION_CATEGORY_GRAPHICS);
	BIND_ENUM_VALUE(BUILD_OPTION_CATEGORY_PHYSICS);
	BIND_ENUM_VALUE(BUILD_OPTION_CATEGORY_TEXT_SYSTEM);
	BIND_ENUM_VALUE(BUILD_OPTION_CATEGORY_MAX);
}

EditorBuildProfile::EditorBuildProfile() {
	reset_build_options();
}

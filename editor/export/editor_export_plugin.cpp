/**************************************************************************/
/*  editor_export_plugin.cpp                                              */

#include "editor_export_plugin.h"

#include "core/config/project_settings.h"
#include "core/object/class_registry.h"
#include "editor/export/editor_export_platform.h"

void EditorExportPlugin::set_export_base_path(const String &in_export_base_path) {
	export_base_path = in_export_base_path;
}

const String &EditorExportPlugin::get_export_base_path() const {
	return export_base_path;
}

void EditorExportPlugin::set_export_preset(const Ref<EditorExportPreset> &in_preset) {
	if (in_preset.is_valid()) {
		export_preset = in_preset;
	}
}

Ref<EditorExportPreset> EditorExportPlugin::get_export_preset() const {
	return export_preset;
}

Ref<EditorExportPlatform> EditorExportPlugin::get_export_platform() const {
	if (export_preset.is_valid()) {
		return export_preset->get_platform();
	} else {
		return Ref<EditorExportPlatform>();
	}
}

void EditorExportPlugin::add_file(const String &in_path, const Vector<uint8_t> &in_file, bool in_remap) {
	ExtraFile ef;
	ef.data = in_file;
	ef.path = in_path;
	ef.remap = in_remap;
	extra_files.push_back(ef);
}

void EditorExportPlugin::add_shared_object(const String &in_path, const Vector<String> &in_tags, const String &in_target) {
	shared_objects.push_back(SharedObject(in_path, in_tags, in_target));
}

void EditorExportPlugin::_add_shared_object(const SharedObject &in_shared_object) {
	shared_objects.push_back(in_shared_object);
}

void EditorExportPlugin::add_apple_embedded_platform_framework(const String &in_path) {
	apple_embedded_platform_frameworks.push_back(in_path);
}

void EditorExportPlugin::add_apple_embedded_platform_embedded_framework(const String &in_path) {
	apple_embedded_platform_embedded_frameworks.push_back(in_path);
}

Vector<String> EditorExportPlugin::get_apple_embedded_platform_frameworks() const {
	return apple_embedded_platform_frameworks;
}

Vector<String> EditorExportPlugin::get_apple_embedded_platform_embedded_frameworks() const {
	return apple_embedded_platform_embedded_frameworks;
}

void EditorExportPlugin::add_apple_embedded_platform_plist_content(const String &in_plist_content) {
	apple_embedded_platform_plist_content += in_plist_content + "\n";
}

String EditorExportPlugin::get_apple_embedded_platform_plist_content() const {
	return apple_embedded_platform_plist_content;
}

void EditorExportPlugin::add_apple_embedded_platform_linker_flags(const String &in_flags_arg) {
	if (apple_embedded_platform_linker_flags.length() > 0) {
		apple_embedded_platform_linker_flags += ' ';
	}
	apple_embedded_platform_linker_flags += in_flags_arg;
}

String EditorExportPlugin::get_apple_embedded_platform_linker_flags() const {
	return apple_embedded_platform_linker_flags;
}

void EditorExportPlugin::add_apple_embedded_platform_bundle_file(const String &in_path) {
	apple_embedded_platform_bundle_files.push_back(in_path);
}

Vector<String> EditorExportPlugin::get_apple_embedded_platform_bundle_files() const {
	return apple_embedded_platform_bundle_files;
}

void EditorExportPlugin::add_apple_embedded_platform_cpp_code(const String &in_code_arg) {
	apple_embedded_platform_cpp_code += in_code_arg;
}

String EditorExportPlugin::get_apple_embedded_platform_cpp_code() const {
	return apple_embedded_platform_cpp_code;
}

void EditorExportPlugin::add_apple_embedded_platform_spm_package(const String &in_url, const String &in_version_arg, const PackedStringArray &in_products) {
	AppleEmbeddedSPMPackage package;
	package.url = in_url;
	package.version = in_version_arg;
	for (const String &product : in_products) {
		package.products.push_back(product);
	}
	apple_embedded_platform_spm_packages.push_back(package);
}

Vector<EditorExportPlugin::AppleEmbeddedSPMPackage> EditorExportPlugin::get_apple_embedded_platform_spm_packages() const {
	return apple_embedded_platform_spm_packages;
}

void EditorExportPlugin::add_macos_plugin_file(const String &in_path) {
	macos_plugin_files.push_back(in_path);
}

const Vector<String> &EditorExportPlugin::get_macos_plugin_files() const {
	return macos_plugin_files;
}

void EditorExportPlugin::add_apple_embedded_platform_project_static_lib(const String &in_path) {
	apple_embedded_platform_project_static_libs.push_back(in_path);
}

Vector<String> EditorExportPlugin::get_apple_embedded_platform_project_static_libs() const {
	return apple_embedded_platform_project_static_libs;
}

Variant EditorExportPlugin::get_option(const StringName &in_name_arg) const {
	RETURN_VALUE_IF(export_preset.is_null(), Variant());
	return export_preset->get(in_name_arg);
}

String EditorExportPlugin::_has_valid_export_configuration(const Ref<EditorExportPlatform> &in_export_platform, const Ref<EditorExportPreset> &in_preset) {
	String warning;
	if (!supports_platform(in_export_platform)) {
		warning += vformat(TTR("Plugin \"%s\" is not supported on \"%s\""), get_name(), in_export_platform->get_name());
		warning += "\n";
		return warning;
	}

	set_export_preset(in_preset);
	List<EditorExportPlatform::ExportOption> options;
	_get_export_options(in_export_platform, &options);
	for (const EditorExportPlatform::ExportOption &E : options) {
		String option_warning = _get_export_option_warning(in_export_platform, E.option.name);
		if (!option_warning.is_empty()) {
			warning += option_warning + "\n";
		}
	}

	return warning;
}

void EditorExportPlugin::_export_file_script(const String &in_path, const String &in_type_arg, const Vector<String> &in_features) {
	ORBLIT_VIRTUAL_CALL(_export_file, in_path, in_type_arg, in_features);
}

void EditorExportPlugin::_export_begin_script(const Vector<String> &in_features, bool in_debug, const String &in_path, int in_flags_arg) {
	ORBLIT_VIRTUAL_CALL(_export_begin, in_features, in_debug, in_path, in_flags_arg);
}

void EditorExportPlugin::_export_end_script() {
	ORBLIT_VIRTUAL_CALL(_export_end);
}

// Customization

bool EditorExportPlugin::_begin_customize_resources(const Ref<EditorExportPlatform> &in_platform, const Vector<String> &in_features) {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_begin_customize_resources, in_platform, in_features, ret);
	return ret;
}

Ref<Resource> EditorExportPlugin::_customize_resource(const Ref<Resource> &in_resource, const String &in_path) {
	Ref<Resource> ret;
	ORBLIT_VIRTUAL_CALL(_customize_resource, in_resource, in_path, ret);
	return ret;
}

bool EditorExportPlugin::_begin_customize_scenes(const Ref<EditorExportPlatform> &in_platform, const Vector<String> &in_features) {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_begin_customize_scenes, in_platform, in_features, ret);
	return ret;
}

Entity *EditorExportPlugin::_customize_scene(Entity *in_root, const String &in_path) {
	Entity *ret = nullptr;
	ORBLIT_VIRTUAL_CALL(_customize_scene, in_root, in_path, ret);
	return ret;
}

uint64_t EditorExportPlugin::_get_customization_configuration_hash() const {
	uint64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_customization_configuration_hash, ret);
	return ret;
}

void EditorExportPlugin::_end_customize_scenes() {
	ORBLIT_VIRTUAL_CALL(_end_customize_scenes);
}

void EditorExportPlugin::_end_customize_resources() {
	ORBLIT_VIRTUAL_CALL(_end_customize_resources);
}

String EditorExportPlugin::get_name() const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_name, ret);
	return ret;
}

bool EditorExportPlugin::supports_platform(const Ref<EditorExportPlatform> &in_export_platform) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_supports_platform, in_export_platform, ret);
	return ret;
}

PackedStringArray EditorExportPlugin::get_export_features(const Ref<EditorExportPlatform> &in_export_platform, bool in_debug) const {
	return _get_export_features(in_export_platform, in_debug);
}

PackedStringArray EditorExportPlugin::get_android_dependencies(const Ref<EditorExportPlatform> &in_export_platform, bool in_debug) const {
	PackedStringArray ret;
	ORBLIT_VIRTUAL_CALL(_get_android_dependencies, in_export_platform, in_debug, ret);
	return ret;
}

PackedStringArray EditorExportPlugin::get_android_dependencies_maven_repos(const Ref<EditorExportPlatform> &in_export_platform, bool in_debug) const {
	PackedStringArray ret;
	ORBLIT_VIRTUAL_CALL(_get_android_dependencies_maven_repos, in_export_platform, in_debug, ret);
	return ret;
}

PackedStringArray EditorExportPlugin::get_android_libraries(const Ref<EditorExportPlatform> &in_export_platform, bool in_debug) const {
	PackedStringArray ret;
	ORBLIT_VIRTUAL_CALL(_get_android_libraries, in_export_platform, in_debug, ret);
	return ret;
}

String EditorExportPlugin::get_android_manifest_activity_element_contents(const Ref<EditorExportPlatform> &in_export_platform, bool in_debug) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_android_manifest_activity_element_contents, in_export_platform, in_debug, ret);
	return ret;
}

String EditorExportPlugin::get_android_manifest_application_element_contents(const Ref<EditorExportPlatform> &in_export_platform, bool in_debug) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_android_manifest_application_element_contents, in_export_platform, in_debug, ret);
	return ret;
}

String EditorExportPlugin::get_android_manifest_element_contents(const Ref<EditorExportPlatform> &in_export_platform, bool in_debug) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_android_manifest_element_contents, in_export_platform, in_debug, ret);
	return ret;
}

PackedByteArray EditorExportPlugin::update_android_prebuilt_manifest(const Ref<EditorExportPlatform> &in_export_platform, const PackedByteArray &in_manifest_data) const {
	PackedByteArray ret;
	ORBLIT_VIRTUAL_CALL(_update_android_prebuilt_manifest, in_export_platform, in_manifest_data, ret);
	return ret;
}

PackedStringArray EditorExportPlugin::_get_export_features(const Ref<EditorExportPlatform> &in_platform, bool in_debug) const {
	PackedStringArray ret;
	ORBLIT_VIRTUAL_CALL(_get_export_features, in_platform, in_debug, ret);
	return ret;
}

void EditorExportPlugin::_get_export_options(const Ref<EditorExportPlatform> &in_platform, List<EditorExportPlatform::ExportOption> *out_options) const {
	TypedArray<Dictionary> ret;
	ORBLIT_VIRTUAL_CALL(_get_export_options, in_platform, ret);
	for (int i = 0; i < ret.size(); i++) {
		Dictionary option = ret[i];
		CONTINUE_IF_MSG(!option.has("option"), "Missing required element 'option'");
		CONTINUE_IF_MSG(!option.has("default_value"), "Missing required element 'default_value'");
		PropertyInfo property_info = PropertyInfo::from_dict(option["option"]);
		Variant default_value = option["default_value"];
		bool update_visibility = option.has("update_visibility") && option["update_visibility"];
		out_options->push_back(EditorExportPlatform::ExportOption(property_info, default_value, update_visibility));
	}
}

bool EditorExportPlugin::_should_update_export_options(const Ref<EditorExportPlatform> &in_platform) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_should_update_export_options, in_platform, ret);
	return ret;
}

bool EditorExportPlugin::_get_export_option_visibility(const Ref<EditorExportPlatform> &in_export_platform, const String &in_option_name) const {
	bool ret = true;
	ORBLIT_VIRTUAL_CALL(_get_export_option_visibility, in_export_platform, in_option_name, ret);
	return ret;
}

String EditorExportPlugin::_get_export_option_warning(const Ref<EditorExportPlatform> &in_export_platform, const String &in_option_name) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_export_option_warning, in_export_platform, in_option_name, ret);
	return ret;
}

Dictionary EditorExportPlugin::_get_export_options_overrides(const Ref<EditorExportPlatform> &in_platform) const {
	Dictionary ret;
	ORBLIT_VIRTUAL_CALL(_get_export_options_overrides, in_platform, ret);
	return ret;
}

void EditorExportPlugin::_export_file(const String &in_path, const String &in_type_arg, const HashSet<String> &in_features) {
}

void EditorExportPlugin::_export_begin(const HashSet<String> &in_features, bool in_debug, const String &in_path, int in_flags_arg) {
}

void EditorExportPlugin::_export_end() {}

void EditorExportPlugin::_end_generate_apple_embedded_project(const String &in_path, bool in_p_will_build_archive) {}

void EditorExportPlugin::end_generate_apple_embedded_project(const String &in_path, bool in_will_build_archive) {
	if (ORBLIT_VIRTUAL_IS_OVERRIDDEN(_end_generate_apple_embedded_project)) {
		ORBLIT_VIRTUAL_CALL(_end_generate_apple_embedded_project, in_path, in_will_build_archive);
	} else {
		_end_generate_apple_embedded_project(in_path, in_will_build_archive);
	}
}

void EditorExportPlugin::skip() {
	skipped = true;
}

void EditorExportPlugin::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_shared_object", "path", "tags", "target"), &EditorExportPlugin::add_shared_object);
	ClassRegistry::bind_method(D_METHOD("add_file", "path", "file", "remap"), &EditorExportPlugin::add_file);

	ClassRegistry::bind_method(D_METHOD("add_apple_embedded_platform_project_static_lib", "path"), &EditorExportPlugin::add_apple_embedded_platform_project_static_lib);
	ClassRegistry::bind_method(D_METHOD("add_apple_embedded_platform_framework", "path"), &EditorExportPlugin::add_apple_embedded_platform_framework);
	ClassRegistry::bind_method(D_METHOD("add_apple_embedded_platform_embedded_framework", "path"), &EditorExportPlugin::add_apple_embedded_platform_embedded_framework);
	ClassRegistry::bind_method(D_METHOD("add_apple_embedded_platform_plist_content", "plist_content"), &EditorExportPlugin::add_apple_embedded_platform_plist_content);
	ClassRegistry::bind_method(D_METHOD("add_apple_embedded_platform_linker_flags", "flags"), &EditorExportPlugin::add_apple_embedded_platform_linker_flags);
	ClassRegistry::bind_method(D_METHOD("add_apple_embedded_platform_bundle_file", "path"), &EditorExportPlugin::add_apple_embedded_platform_bundle_file);
	ClassRegistry::bind_method(D_METHOD("add_apple_embedded_platform_cpp_code", "code"), &EditorExportPlugin::add_apple_embedded_platform_cpp_code);
	ClassRegistry::bind_method(D_METHOD("add_apple_embedded_platform_spm_package", "url", "version", "products"), &EditorExportPlugin::add_apple_embedded_platform_spm_package);

	ClassRegistry::bind_method(D_METHOD("add_macos_plugin_file", "path"), &EditorExportPlugin::add_macos_plugin_file);
	ClassRegistry::bind_method(D_METHOD("skip"), &EditorExportPlugin::skip);
	ClassRegistry::bind_method(D_METHOD("get_option", "name"), &EditorExportPlugin::get_option);

	ClassRegistry::bind_method(D_METHOD("get_export_preset"), &EditorExportPlugin::get_export_preset);
	ClassRegistry::bind_method(D_METHOD("get_export_platform"), &EditorExportPlugin::get_export_platform);

	ORBLIT_VIRTUAL_BIND(_export_file, "path", "type", "features");
	ORBLIT_VIRTUAL_BIND(_export_begin, "features", "is_debug", "path", "flags");
	ORBLIT_VIRTUAL_BIND(_export_end);
	ORBLIT_VIRTUAL_BIND(_end_generate_apple_embedded_project, "path", "will_build_archive");

	ORBLIT_VIRTUAL_BIND(_begin_customize_resources, "platform", "features");
	ORBLIT_VIRTUAL_BIND(_customize_resource, "resource", "path");

	ORBLIT_VIRTUAL_BIND(_begin_customize_scenes, "platform", "features");
	ORBLIT_VIRTUAL_BIND(_customize_scene, "scene", "path");

	ORBLIT_VIRTUAL_BIND(_get_customization_configuration_hash);

	ORBLIT_VIRTUAL_BIND(_end_customize_scenes);
	ORBLIT_VIRTUAL_BIND(_end_customize_resources);

	ORBLIT_VIRTUAL_BIND(_get_export_options, "platform");
	ORBLIT_VIRTUAL_BIND(_get_export_options_overrides, "platform");
	ORBLIT_VIRTUAL_BIND(_should_update_export_options, "platform");
	ORBLIT_VIRTUAL_BIND(_get_export_option_visibility, "platform", "option");
	ORBLIT_VIRTUAL_BIND(_get_export_option_warning, "platform", "option");

	ORBLIT_VIRTUAL_BIND(_get_export_features, "platform", "debug");
	ORBLIT_VIRTUAL_BIND(_get_name);

	ORBLIT_VIRTUAL_BIND(_supports_platform, "platform");

	ORBLIT_VIRTUAL_BIND(_get_android_dependencies, "platform", "debug");
	ORBLIT_VIRTUAL_BIND(_get_android_dependencies_maven_repos, "platform", "debug");
	ORBLIT_VIRTUAL_BIND(_get_android_libraries, "platform", "debug");
	ORBLIT_VIRTUAL_BIND(_get_android_manifest_activity_element_contents, "platform", "debug");
	ORBLIT_VIRTUAL_BIND(_get_android_manifest_application_element_contents, "platform", "debug");
	ORBLIT_VIRTUAL_BIND(_get_android_manifest_element_contents, "platform", "debug");
	ORBLIT_VIRTUAL_BIND(_update_android_prebuilt_manifest, "platform", "manifest_data");
}

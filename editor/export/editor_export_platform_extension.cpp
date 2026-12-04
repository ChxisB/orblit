/**************************************************************************/
/*  editor_export_platform_extension.cpp                                  */

#include "editor_export_platform_extension.h"

#include "core/object/class_registry.h"
#include "scene/resources/image_texture.h"

void EditorExportPlatformExtension::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_config_error", "error_text"), &EditorExportPlatformExtension::set_config_error);
	ClassRegistry::bind_method(D_METHOD("get_config_error"), &EditorExportPlatformExtension::get_config_error);

	ClassRegistry::bind_method(D_METHOD("set_config_missing_templates", "missing_templates"), &EditorExportPlatformExtension::set_config_missing_templates);
	ClassRegistry::bind_method(D_METHOD("get_config_missing_templates"), &EditorExportPlatformExtension::get_config_missing_templates);

	ORBLIT_VIRTUAL_BIND(_get_preset_features, "preset");
	ORBLIT_VIRTUAL_BIND(_is_executable, "path");
	ORBLIT_VIRTUAL_BIND(_get_export_options);
	ORBLIT_VIRTUAL_BIND(_should_update_export_options);
	ORBLIT_VIRTUAL_BIND(_get_export_option_visibility, "preset", "option");
	ORBLIT_VIRTUAL_BIND(_get_export_option_warning, "preset", "option");

	ORBLIT_VIRTUAL_BIND(_get_os_name);
	ORBLIT_VIRTUAL_BIND(_get_name);
	ORBLIT_VIRTUAL_BIND(_get_logo);

	ORBLIT_VIRTUAL_BIND(_poll_export);
	ORBLIT_VIRTUAL_BIND(_get_options_count);
	ORBLIT_VIRTUAL_BIND(_get_options_tooltip);

	ORBLIT_VIRTUAL_BIND(_get_option_icon, "device");

	ORBLIT_VIRTUAL_BIND(_get_option_label, "device");
	ORBLIT_VIRTUAL_BIND(_get_option_tooltip, "device");
	ORBLIT_VIRTUAL_BIND(_get_device_architecture, "device");

	ORBLIT_VIRTUAL_BIND(_cleanup);

	ORBLIT_VIRTUAL_BIND(_run, "preset", "device", "debug_flags");
	ORBLIT_VIRTUAL_BIND(_get_run_icon);

	ORBLIT_VIRTUAL_BIND(_can_export, "preset", "debug");
	ORBLIT_VIRTUAL_BIND(_has_valid_export_configuration, "preset", "debug");
	ORBLIT_VIRTUAL_BIND(_has_valid_project_configuration, "preset");

	ORBLIT_VIRTUAL_BIND(_get_binary_extensions, "preset");

	ORBLIT_VIRTUAL_BIND(_export_project, "preset", "debug", "path", "flags");
	ORBLIT_VIRTUAL_BIND(_export_pack, "preset", "debug", "path", "flags");
	ORBLIT_VIRTUAL_BIND(_export_zip, "preset", "debug", "path", "flags");
	ORBLIT_VIRTUAL_BIND(_export_pack_patch, "preset", "debug", "path", "patches", "flags");
	ORBLIT_VIRTUAL_BIND(_export_zip_patch, "preset", "debug", "path", "patches", "flags");

	ORBLIT_VIRTUAL_BIND(_get_platform_features);

	ORBLIT_VIRTUAL_BIND(_get_debug_protocol);

	ORBLIT_VIRTUAL_BIND(_initialize);
}

void EditorExportPlatformExtension::get_preset_features(const Ref<EditorExportPreset> &in_preset, List<String> *out_features) const {
	Vector<String> ret;
	if (ORBLIT_VIRTUAL_CALL(_get_preset_features, in_preset, ret) && out_features) {
		for (const String &E : ret) {
			out_features->push_back(E);
		}
	}
}

bool EditorExportPlatformExtension::is_executable(const String &in_path) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_is_executable, in_path, ret);
	return ret;
}

void EditorExportPlatformExtension::get_export_options(List<ExportOption> *out_options) const {
	TypedArray<Dictionary> ret;
	if (ORBLIT_VIRTUAL_CALL(_get_export_options, ret) && out_options) {
		for (const Variant &var : ret) {
			const Dictionary &d = var;
			CONTINUE_IF(!d.has("name"));
			CONTINUE_IF(!d.has("type"));

			PropertyInfo pinfo = PropertyInfo::from_dict(d);
			CONTINUE_IF(pinfo.name.is_empty() && (pinfo.usage & PROPERTY_USAGE_STORAGE));
			CONTINUE_IF(pinfo.type < 0 || pinfo.type >= Variant::VARIANT_MAX);

			Variant default_value;
			if (d.has("default_value")) {
				default_value = d["default_value"];
			}
			bool update_visibility = false;
			if (d.has("update_visibility")) {
				update_visibility = d["update_visibility"];
			}
			bool required = false;
			if (d.has("required")) {
				required = d["required"];
			}

			out_options->push_back(ExportOption(pinfo, default_value, update_visibility, required));
		}
	}
}

bool EditorExportPlatformExtension::should_update_export_options() {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_should_update_export_options, ret);
	return ret;
}

bool EditorExportPlatformExtension::get_export_option_visibility(const EditorExportPreset *in_preset, const String &in_option) const {
	bool ret = true;
	ORBLIT_VIRTUAL_CALL(_get_export_option_visibility, Ref<EditorExportPreset>(in_preset), in_option, ret);
	return ret;
}

String EditorExportPlatformExtension::get_export_option_warning(const EditorExportPreset *in_preset, const StringName &in_name_arg) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_export_option_warning, Ref<EditorExportPreset>(in_preset), in_name_arg, ret);
	return ret;
}

String EditorExportPlatformExtension::get_os_name() const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_os_name, ret);
	return ret;
}

String EditorExportPlatformExtension::get_name() const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_name, ret);
	return ret;
}

Ref<Texture2D> EditorExportPlatformExtension::get_logo() const {
	Ref<Texture2D> ret;
	ORBLIT_VIRTUAL_CALL(_get_logo, ret);
	return ret;
}

bool EditorExportPlatformExtension::poll_export() {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_poll_export, ret);
	return ret;
}

int EditorExportPlatformExtension::get_options_count() const {
	int ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_options_count, ret);
	return ret;
}

String EditorExportPlatformExtension::get_options_tooltip() const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_options_tooltip, ret);
	return ret;
}

Ref<Texture2D> EditorExportPlatformExtension::get_option_icon(int in_index) const {
	Ref<Texture2D> ret;
	if (ORBLIT_VIRTUAL_CALL(_get_option_icon, in_index, ret)) {
		return ret;
	}
	return EditorExportPlatform::get_option_icon(in_index);
}

String EditorExportPlatformExtension::get_option_label(int in_device_arg) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_option_label, in_device_arg, ret);
	return ret;
}

String EditorExportPlatformExtension::get_option_tooltip(int in_device_arg) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_option_tooltip, in_device_arg, ret);
	return ret;
}

String EditorExportPlatformExtension::get_device_architecture(int in_device_arg) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_device_architecture, in_device_arg, ret);
	return ret;
}

void EditorExportPlatformExtension::cleanup() {
	ORBLIT_VIRTUAL_CALL(_cleanup);
}

Error EditorExportPlatformExtension::run(const Ref<EditorExportPreset> &in_preset, int in_device_arg, BitField<EditorExportPlatform::DebugFlags> in_debug_flags) {
	Error ret = OK;
	ORBLIT_VIRTUAL_CALL(_run, in_preset, in_device_arg, in_debug_flags, ret);
	return ret;
}

Ref<Texture2D> EditorExportPlatformExtension::get_run_icon() const {
	Ref<Texture2D> ret;
	if (ORBLIT_VIRTUAL_CALL(_get_run_icon, ret)) {
		return ret;
	}
	return EditorExportPlatform::get_run_icon();
}

bool EditorExportPlatformExtension::can_export(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug) const {
	bool ret = false;
	config_error = out_error_arg;
	config_missing_templates = out_missing_templates;
	if (ORBLIT_VIRTUAL_CALL(_can_export, in_preset, in_debug, ret)) {
		out_error_arg = config_error;
		out_missing_templates = config_missing_templates;
		return ret;
	}
	return EditorExportPlatform::can_export(in_preset, out_error_arg, out_missing_templates, in_debug);
}

bool EditorExportPlatformExtension::has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug) const {
	bool ret = false;
	config_error = out_error_arg;
	config_missing_templates = out_missing_templates;
	if (ORBLIT_VIRTUAL_CALL(_has_valid_export_configuration, in_preset, in_debug, ret)) {
		out_error_arg = config_error;
		out_missing_templates = config_missing_templates;
	}
	return ret;
}

bool EditorExportPlatformExtension::has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const {
	bool ret = false;
	config_error = out_error_arg;
	if (ORBLIT_VIRTUAL_CALL(_has_valid_project_configuration, in_preset, ret)) {
		out_error_arg = config_error;
	}
	return ret;
}

List<String> EditorExportPlatformExtension::get_binary_extensions(const Ref<EditorExportPreset> &in_preset) const {
	List<String> ret_list;
	Vector<String> ret;
	if (ORBLIT_VIRTUAL_CALL(_get_binary_extensions, in_preset, ret)) {
		for (const String &E : ret) {
			ret_list.push_back(E);
		}
	}
	return ret_list;
}

Error EditorExportPlatformExtension::export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, bool in_notify) {
	ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg, in_notify);

	Error ret = FAILED;
	ORBLIT_VIRTUAL_CALL(_export_project, in_preset, in_debug, in_path, in_flags_arg, ret);
	return ret;
}

Error EditorExportPlatformExtension::export_pack(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg);

	Error ret = FAILED;
	if (ORBLIT_VIRTUAL_CALL(_export_pack, in_preset, in_debug, in_path, in_flags_arg, ret)) {
		return ret;
	}
	return save_pack(in_preset, in_debug, in_path);
}

Error EditorExportPlatformExtension::export_zip(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg);

	Error ret = FAILED;
	if (ORBLIT_VIRTUAL_CALL(_export_zip, in_preset, in_debug, in_path, in_flags_arg, ret)) {
		return ret;
	}
	return save_zip(in_preset, in_debug, in_path);
}

Error EditorExportPlatformExtension::export_pack_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, const Vector<String> &in_patches, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg);

	RETURN_IF_ERROR(_load_patches(in_preset, in_patches.is_empty() ? in_preset->get_patches() : in_patches));

	Error ret = FAILED;
	if (ORBLIT_VIRTUAL_CALL(_export_pack_patch, in_preset, in_debug, in_path, in_patches, in_flags_arg, ret)) {
		_unload_patches();
		return ret;
	}

	Error err = save_pack_patch(in_preset, in_debug, in_path);
	_unload_patches();
	return err;
}

Error EditorExportPlatformExtension::export_zip_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, const Vector<String> &in_patches, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg);

	RETURN_IF_ERROR(_load_patches(in_preset, in_patches.is_empty() ? in_preset->get_patches() : in_patches));

	Error ret = FAILED;
	if (ORBLIT_VIRTUAL_CALL(_export_zip_patch, in_preset, in_debug, in_path, in_patches, in_flags_arg, ret)) {
		_unload_patches();
		return ret;
	}

	Error err = save_zip_patch(in_preset, in_debug, in_path);
	_unload_patches();
	return err;
}

void EditorExportPlatformExtension::get_platform_features(List<String> *out_features) const {
	Vector<String> ret;
	if (ORBLIT_VIRTUAL_CALL(_get_platform_features, ret) && out_features) {
		for (const String &E : ret) {
			out_features->push_back(E);
		}
	}
}

String EditorExportPlatformExtension::get_debug_protocol() const {
	String ret;
	if (ORBLIT_VIRTUAL_CALL(_get_debug_protocol, ret)) {
		return ret;
	}
	return EditorExportPlatform::get_debug_protocol();
}

void EditorExportPlatformExtension::initialize() {
	ORBLIT_VIRTUAL_CALL(_initialize);
}

EditorExportPlatformExtension::EditorExportPlatformExtension() {
	//NOP
}

EditorExportPlatformExtension::~EditorExportPlatformExtension() {
	//NOP
}

/**************************************************************************/
/*  editor_import_plugin.cpp                                              */

#include "editor_import_plugin.h"

#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "editor/file_system/editor_file_system.h"

String EditorImportPlugin::get_importer_name() const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_importer_name, ret);
	return ret;
}

String EditorImportPlugin::get_visible_name() const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_visible_name, ret);
	return ret;
}

void EditorImportPlugin::get_recognized_extensions(List<String> *in_extensions) const {
	Vector<String> extensions;
	ORBLIT_VIRTUAL_CALL(_get_recognized_extensions, extensions);
	for (int i = 0; i < extensions.size(); i++) {
		in_extensions->push_back(extensions[i]);
	}
}

String EditorImportPlugin::get_preset_name(int in_idx_arg) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_preset_name, in_idx_arg, ret);
	return ret;
}

int EditorImportPlugin::get_preset_count() const {
	int ret;
	if (ORBLIT_VIRTUAL_CALL(_get_preset_count, ret)) {
		return ret;
	}
	return 0;
}

String EditorImportPlugin::get_save_extension() const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_save_extension, ret);
	return ret;
}

String EditorImportPlugin::get_resource_type() const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_resource_type, ret);
	return ret;
}

float EditorImportPlugin::get_priority() const {
	float ret;
	if (ORBLIT_VIRTUAL_CALL(_get_priority, ret)) {
		return ret;
	}
	return 1.0;
}

int EditorImportPlugin::get_import_order() const {
	int ret;
	if (ORBLIT_VIRTUAL_CALL(_get_import_order, ret)) {
		return ret;
	}
	return IMPORT_ORDER_DEFAULT;
}

int EditorImportPlugin::get_format_version() const {
	int ret = 0;
	if (ORBLIT_VIRTUAL_CALL(_get_format_version, ret)) {
		return ret;
	}
	return 0;
}

void EditorImportPlugin::get_import_options(const String &in_path, List<ResourceImporter::ImportOption> *out_options, int in_preset) const {
	Array needed = { "name", "default_value" };
	TypedArray<Dictionary> options;
	ORBLIT_VIRTUAL_CALL(_get_import_options, in_path, in_preset, options);
	for (int i = 0; i < options.size(); i++) {
		Dictionary d = options[i];
		RETURN_IF(!d.has_all(needed));
		String name = d["name"];
		Variant default_value = d["default_value"];

		PropertyHint hint = PROPERTY_HINT_NONE;
		if (d.has("property_hint")) {
			hint = (PropertyHint)d["property_hint"].operator int64_t();
		}

		String hint_string;
		if (d.has("hint_string")) {
			hint_string = d["hint_string"];
		}

		uint32_t usage = PROPERTY_USAGE_DEFAULT;
		if (d.has("usage")) {
			usage = d["usage"];
		}

		ImportOption option(PropertyInfo(default_value.get_type(), name, hint, hint_string, usage), default_value);
		out_options->push_back(option);
	}
}

bool EditorImportPlugin::get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	Dictionary d;
	HashMap<StringName, Variant>::ConstIterator E = in_options.begin();
	while (E) {
		d[E->key] = E->value;
		++E;
	}
	bool visible = false;
	if (ORBLIT_VIRTUAL_CALL(_get_option_visibility, in_path, in_option, d, visible)) {
		return visible;
	}
	return true;
}

Error EditorImportPlugin::import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files, Variant *out_metadata) {
	Dictionary options;
	TypedArray<String> platform_variants, gen_files;

	HashMap<StringName, Variant>::ConstIterator E = in_options.begin();
	while (E) {
		options[E->key] = E->value;
		++E;
	}

	Error err = OK;
	ORBLIT_VIRTUAL_CALL(_import, in_source_file, in_save_path, options, platform_variants, gen_files, err);
	for (int i = 0; i < platform_variants.size(); i++) {
		out_platform_variants->push_back(platform_variants[i]);
	}
	for (int i = 0; i < gen_files.size(); i++) {
		out_gen_files->push_back(gen_files[i]);
	}
	return err;
}

bool EditorImportPlugin::can_import_threaded() const {
	bool ret = false;
	if (ORBLIT_VIRTUAL_CALL(_can_import_threaded, ret)) {
		return ret;
	} else {
		return ResourceImporter::can_import_threaded();
	}
}

Error EditorImportPlugin::_append_import_external_resource(const String &in_file, const Dictionary &in_custom_options, const String &in_custom_importer, Variant in_generator_parameters) {
	HashMap<StringName, Variant> options;
	for (const KeyValue<Variant, Variant> &kv : in_custom_options) {
		options.insert(kv.key, kv.value);
	}
	return append_import_external_resource(in_file, options, in_custom_importer, in_generator_parameters);
}

Error EditorImportPlugin::append_import_external_resource(const String &in_file, const HashMap<StringName, Variant> &in_custom_options, const String &in_custom_importer, Variant in_generator_parameters) {
	RETURN_VALUE_IF_MSG(!EditorFileSystem::get_singleton()->is_importing(), ERR_INVALID_PARAMETER, "Can only append files to import during a current reimport process.");
	return EditorFileSystem::get_singleton()->reimport_append(in_file, in_custom_options, in_custom_importer, in_generator_parameters);
}

void EditorImportPlugin::register_members() {
	ORBLIT_VIRTUAL_BIND(_get_importer_name)
	ORBLIT_VIRTUAL_BIND(_get_visible_name)
	ORBLIT_VIRTUAL_BIND(_get_preset_count)
	ORBLIT_VIRTUAL_BIND(_get_preset_name, "preset_index")
	ORBLIT_VIRTUAL_BIND(_get_recognized_extensions)
	ORBLIT_VIRTUAL_BIND(_get_import_options, "path", "preset_index")
	ORBLIT_VIRTUAL_BIND(_get_save_extension)
	ORBLIT_VIRTUAL_BIND(_get_resource_type)
	ORBLIT_VIRTUAL_BIND(_get_priority)
	ORBLIT_VIRTUAL_BIND(_get_import_order)
	ORBLIT_VIRTUAL_BIND(_get_format_version)
	ORBLIT_VIRTUAL_BIND(_get_option_visibility, "path", "option_name", "options")
	ORBLIT_VIRTUAL_BIND(_import, "source_file", "save_path", "options", "platform_variants", "gen_files");
	ORBLIT_VIRTUAL_BIND(_can_import_threaded);
	ClassRegistry::bind_method(D_METHOD("append_import_external_resource", "path", "custom_options", "custom_importer", "generator_parameters"), &EditorImportPlugin::_append_import_external_resource, DEFVAL(Dictionary()), DEFVAL(String()), DEFVAL(Variant()));
}

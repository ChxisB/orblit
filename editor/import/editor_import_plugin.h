/**************************************************************************/
/*  editor_import_plugin.h                                                */

#pragma once

#include "core/io/resource_importer.h"
#include "core/variant/typed_array.h"

class EditorImportPlugin : public ResourceImporter {
	ORBLIT_CLASS(EditorImportPlugin, ResourceImporter);

protected:
	static void register_members();

	ORBLIT_VIRTUAL0RC_REQUIRED(String, _get_importer_name)
	ORBLIT_VIRTUAL0RC_REQUIRED(String, _get_visible_name)
	ORBLIT_VIRTUAL0RC(int, _get_preset_count)
	ORBLIT_VIRTUAL1RC_REQUIRED(String, _get_preset_name, int)
	ORBLIT_VIRTUAL0RC_REQUIRED(Vector<String>, _get_recognized_extensions)
	ORBLIT_VIRTUAL2RC_REQUIRED(TypedArray<Dictionary>, _get_import_options, String, int)
	ORBLIT_VIRTUAL0RC_REQUIRED(String, _get_save_extension)
	ORBLIT_VIRTUAL0RC_REQUIRED(String, _get_resource_type)
	ORBLIT_VIRTUAL0RC(float, _get_priority)
	ORBLIT_VIRTUAL0RC(int, _get_import_order)
	ORBLIT_VIRTUAL0RC(int, _get_format_version)
	ORBLIT_VIRTUAL3RC(bool, _get_option_visibility, String, StringName, Dictionary)
	ORBLIT_VIRTUAL5RC_REQUIRED(Error, _import, String, String, Dictionary, TypedArray<String>, TypedArray<String>)
	ORBLIT_VIRTUAL0RC(bool, _can_import_threaded)

	Error _append_import_external_resource(const String &in_file, const Dictionary &in_custom_options = Dictionary(), const String &in_custom_importer = String(), Variant in_generator_parameters = Variant());

public:
	virtual String get_importer_name() const override;
	virtual String get_visible_name() const override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual String get_preset_name(int in_idx_arg) const override;
	virtual int get_preset_count() const override;
	virtual String get_save_extension() const override;
	virtual String get_resource_type() const override;
	virtual float get_priority() const override;
	virtual int get_import_order() const override;
	virtual int get_format_version() const override;
	virtual void get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset) const override;
	virtual bool get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const override;
	virtual Error import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files, Variant *out_metadata = nullptr) override;
	virtual bool can_import_threaded() const override;
	Error append_import_external_resource(const String &in_file, const HashMap<StringName, Variant> &in_custom_options = HashMap<StringName, Variant>(), const String &in_custom_importer = String(), Variant in_generator_parameters = Variant());
};

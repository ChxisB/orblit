/**************************************************************************/
/*  resource_importer_obj.h                                               */

#pragma once

#include "editor/import/spatial/resource_importer_scene.h"

class EditorOBJImporter : public EditorSceneFormatImporter {
	ORBLIT_CLASS(EditorOBJImporter, EditorSceneFormatImporter);

public:
	virtual void get_extensions(List<String> *out_extensions) const override;
	virtual Entity *import_scene(const String &in_path, uint32_t in_flags_arg, const HashMap<StringName, Variant> &in_options, List<String> *out_missing_deps, Error *out_err = nullptr) override;
};

class ResourceImporterOBJ : public ResourceImporter {
	ORBLIT_CLASS(ResourceImporterOBJ, ResourceImporter);

public:
	virtual String get_importer_name() const override;
	virtual String get_visible_name() const override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual String get_save_extension() const override;
	virtual String get_resource_type() const override;
	virtual int get_format_version() const override;

	virtual int get_preset_count() const override;
	virtual String get_preset_name(int in_idx_arg) const override;

	virtual void get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset = 0) const override;
	virtual bool get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const override;

	virtual Error import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files = nullptr, Variant *out_metadata = nullptr) override;
};

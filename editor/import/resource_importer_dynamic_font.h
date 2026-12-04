/**************************************************************************/
/*  resource_importer_dynamic_font.h                                      */

#pragma once

#include "core/io/resource_importer.h"

class ResourceImporterDynamicFont : public ResourceImporter {
	ORBLIT_CLASS(ResourceImporterDynamicFont, ResourceImporter);

	enum Presets {
		PRESET_DYNAMIC,
		PRESET_MSDF,
		PRESET_MAX
	};

public:
	virtual String get_importer_name() const override;
	virtual String get_visible_name() const override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual String get_save_extension() const override;
	virtual String get_resource_type() const override;
	virtual void get_build_dependencies(const String &in_path, HashSet<String> *out_build_dependencies) override;

	virtual int get_preset_count() const override;
	virtual String get_preset_name(int in_idx_arg) const override;

	virtual void get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset = 0) const override;
	virtual bool get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const override;

	bool has_advanced_options() const override;
	void show_advanced_options(const String &in_path) override;

	virtual Error import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files = nullptr, Variant *out_metadata = nullptr) override;

	virtual bool can_import_threaded() const override { return true; }
};

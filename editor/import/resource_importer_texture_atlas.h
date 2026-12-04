/**************************************************************************/
/*  resource_importer_texture_atlas.h                                     */

#pragma once

#include "core/io/image.h"
#include "core/io/resource_importer.h"
class ResourceImporterTextureAtlas : public ResourceImporter {
	ORBLIT_CLASS(ResourceImporterTextureAtlas, ResourceImporter);

	struct PackData {
		Rect2 region;
		bool is_cropped = false;
		bool is_mesh = false;
		Vector<int> chart_pieces; //one for region, many for mesh
		Vector<Vector<Vector2>> chart_vertices; //for mesh
		Ref<Image> image;
	};

public:
	enum ImportMode {
		IMPORT_MODE_REGION,
		IMPORT_MODE_2D_MESH
	};

	virtual String get_importer_name() const override;
	virtual String get_visible_name() const override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual String get_save_extension() const override;
	virtual String get_resource_type() const override;

	virtual int get_preset_count() const override;
	virtual String get_preset_name(int in_idx_arg) const override;

	virtual void get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset = 0) const override;
	virtual bool get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const override;
	virtual String get_option_group_file() const override;

	virtual Error import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files = nullptr, Variant *out_metadata = nullptr) override;
	virtual Error import_group_file(const String &in_group_file, const HashMap<String, HashMap<StringName, Variant>> &in_source_file_options, const HashMap<String, String> &in_base_paths) override;

	virtual bool can_import_threaded() const override { return true; }
};

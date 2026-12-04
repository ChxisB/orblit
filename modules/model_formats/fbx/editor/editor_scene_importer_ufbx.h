/**************************************************************************/
/*  editor_scene_importer_ufbx.h                                          */

#pragma once

#include "editor/import/spatial/resource_importer_scene.h"

class Animation;
class Entity;

class EditorSceneFormatImporterUFBX : public EditorSceneFormatImporter {
	ORBLIT_CLASS(EditorSceneFormatImporterUFBX, EditorSceneFormatImporter);

public:
	enum FBX_IMPORTER_TYPE {
		FBX_IMPORTER_UFBX,
		FBX_IMPORTER_FBX2GLTF,
	};
	virtual void get_extensions(List<String> *out_extensions) const override;
	virtual Entity *import_scene(const String &in_path, uint32_t in_flags_arg,
			const HashMap<StringName, Variant> &in_options,
			List<String> *out_missing_deps, Error *out_err = nullptr) override;
	virtual void get_import_options(const String &in_path,
			List<ResourceImporter::ImportOption> *out_options) override;
	virtual Variant get_option_visibility(const String &in_path, const String &in_scene_import_type, const String &in_option,
			const HashMap<StringName, Variant> &in_options) override;
	virtual void handle_compatibility_options(HashMap<StringName, Variant> &in_import_params) const override;
};

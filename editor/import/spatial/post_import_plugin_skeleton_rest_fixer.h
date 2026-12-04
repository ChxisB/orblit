/**************************************************************************/
/*  post_import_plugin_skeleton_rest_fixer.h                              */

#pragma once

#include "editor/import/spatial/resource_importer_scene.h"

class PostImportPluginSkeletonRestFixer : public EditorScenePostImportPlugin {
	ORBLIT_CLASS(PostImportPluginSkeletonRestFixer, EditorScenePostImportPlugin);

public:
	virtual void get_internal_import_options(InternalImportCategory in_category, List<ResourceImporter::ImportOption> *out_options) override;
	virtual Variant get_internal_option_visibility(InternalImportCategory in_category, const String &in_scene_import_type, const String &in_option, const HashMap<StringName, Variant> &in_options) const override;
	virtual void internal_process(InternalImportCategory in_category, Entity *in_base_scene, Entity *in_node_arg, Ref<Resource> in_resource, const Dictionary &in_options) override;
};

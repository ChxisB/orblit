/**************************************************************************/
/*  post_import_plugin_skeleton_renamer.h                                 */

#pragma once

#include "editor/import/spatial/resource_importer_scene.h"

class PostImportPluginSkeletonRenamer : public EditorScenePostImportPlugin {
	ORBLIT_CLASS(PostImportPluginSkeletonRenamer, EditorScenePostImportPlugin);

public:
	virtual void get_internal_import_options(InternalImportCategory in_category, List<ResourceImporter::ImportOption> *out_options) override;
	virtual void internal_process(InternalImportCategory in_category, Entity *in_base_scene, Entity *in_node_arg, Ref<Resource> in_resource, const Dictionary &in_options) override;

	void _internal_process(InternalImportCategory in_category, Entity *in_base_scene, Entity *in_node_arg, Ref<Resource> in_resource, const Dictionary &in_options, const HashMap<String, String> &in_rename_map);
};

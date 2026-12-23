/**************************************************************************/
/*  editor_export_platform_customize.h                                    */

#pragma once

#include "core/containers/local_vector.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/editor_export_plugin.h"
#include "editor/export/export_file_cache.h"

class Entity;

// Lets export plugins rewrite resources and scenes, and keeps the rewritten
// files between exports.
class EditorExportPlatform::Customizer {
public:
	LocalVector<Ref<EditorExportPlugin>> resource_plugins;
	LocalVector<Ref<EditorExportPlugin>> scene_plugins;
	ExportFileCache cache;
	// Where rewritten files go.
	String export_base_path;

	[[nodiscard]] bool has_plugins() const { return !resource_plugins.is_empty() || !scene_plugins.is_empty(); }

	// The file to export in place of a resource or scene, often the source itself.
	// Forcing saves it in binary form even when no plugin changes it.
	String _export_customize(const String &in_path, bool in_force_save);

private:
	// The file it was saved to. Empty when the source can be exported as it is.
	// False when the source could not be loaded or the result not saved.
	bool _customize_scene_file(const String &in_path, bool in_force_save, String &r_saved_path);
	bool _customize_resource_file(const String &in_path, bool in_force_save, String &r_saved_path);
	String _target_path(const String &in_path, const String &in_extension) const;

	// Each of these returns true when something was changed.
	bool _replace_resource(Ref<Resource> &r_res, const String &in_path);
	bool _customize_dictionary(Dictionary &r_dict);
	bool _customize_array(Array &r_array);
	bool _customize_object(Object *in_object);
	bool _customize_property(Object *in_object, const PropertyInfo &in_property);
	bool _customize_scene_nodes(Entity *in_root, Entity *in_node);

	template <typename Store>
	bool _customize_value(const Variant &in_value, const Store &in_store);
	template <typename Store>
	bool _customize_held(const Variant &in_value, const Store &in_store);
};

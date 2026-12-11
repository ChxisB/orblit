/**************************************************************************/
/*  scene_import_settings_data.h                                          */

#pragma once

#include "editor/import/spatial/resource_importer_scene.h"

// What the inspector edits: the settings of whichever row is picked in the import dialog.
class SceneImportSettingsData : public Object {
	ORBLIT_CLASS(SceneImportSettingsData, Object)

	friend class SceneImportSettingsDialog;

	// Null until something is picked. Holds only the values that differ from the defaults.
	HashMap<StringName, Variant> *settings = nullptr;
	HashMap<StringName, Variant> current;
	HashMap<StringName, Variant> defaults;
	List<ResourceImporter::ImportOption> options;
	Vector<String> animation_list;

	bool hide_options = false;
	String path;

	ResourceImporterScene::InternalImportCategory category = ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_MAX;

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *out_list) const;

	void _load_options(const List<ResourceImporter::ImportOption> &in_options);
	void _store(const StringName &in_name_arg, const Variant &in_value);
	void _refresh_view(const StringName &in_name_arg) const;
	[[nodiscard]] bool _is_option_shown(const Ref<ResourceImporterScene> &in_importer, const String &in_name) const;
	void handle_special_properties(PropertyInfo &out_option) const;
	void _forget_unused_library() const;
	void _offer_animations(PropertyInfo &out_option) const;
};

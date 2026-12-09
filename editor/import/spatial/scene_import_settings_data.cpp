/**************************************************************************/
/*  scene_import_settings_data.cpp                                        */

#include "scene_import_settings_data.h"

#include "editor/import/spatial/scene_import_settings.h"
#include "scene/resources/animation_library.h"

static Vector<String> _get_library_animation_names(const Ref<AnimationLibrary> &in_library) {
	LocalVector<StringName> listed;
	in_library->get_animation_list(&listed);
	Vector<String> names;
	for (const StringName &listed_name : listed) {
		names.push_back(listed_name);
	}
	return names;
}

bool SceneImportSettingsData::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (!settings) {
		return false;
	}
	_store(in_name_arg, in_value);
	_refresh_view(in_name_arg);
	return true;
}

void SceneImportSettingsData::_store(const StringName &in_name_arg, const Variant &in_value) {
	// Keeping defaults out of the settings keeps the saved import file small.
	if (defaults.has(in_name_arg) && defaults[in_name_arg] == in_value) {
		settings->erase(in_name_arg);
	} else {
		(*settings)[in_name_arg] = in_value;
	}
	current[in_name_arg] = in_value;
}

void SceneImportSettingsData::_refresh_view(const StringName &in_name_arg) const {
	SceneImportSettingsDialog *dialog = SceneImportSettingsDialog::get_singleton();
	// Any option of a mesh node can change the shape of its collider.
	if (category == ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE) {
		dialog->request_generate_collider();
	}

	Ref<ResourceImporterScene> importer = dialog->get_resource_importer_scene();
	const bool redraw = category == ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_MAX
			? importer->get_option_visibility(path, in_name_arg, current)
			: importer->get_internal_option_update_view_required(category, in_name_arg, current);
	if (redraw) {
		dialog->update_view();
	}
}

bool SceneImportSettingsData::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const Variant *found = settings ? settings->getptr(in_name_arg) : nullptr;
	if (!found) {
		found = defaults.getptr(in_name_arg);
	}
	if (!found) {
		return false;
	}
	out_ret = *found;
	return true;
}

void SceneImportSettingsData::_load_options(const List<ResourceImporter::ImportOption> &in_options) {
	defaults.clear();
	current.clear();
	if (settings) {
		for (const ResourceImporter::ImportOption &E : in_options) {
			const StringName name = E.option.name;
			defaults[name] = E.default_value;
			// Visibility checks fail when any value is missing.
			current[name] = settings->has(name) ? (*settings)[name] : E.default_value;
		}
	}
	options = in_options;
}

bool SceneImportSettingsData::_is_option_shown(const Ref<ResourceImporterScene> &in_importer, const String &in_name) const {
	if (category == ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_MAX) {
		return in_importer->get_option_visibility(path, in_name, current);
	}
	return in_importer->get_internal_option_visibility(category, in_name, current);
}

void SceneImportSettingsData::_get_property_list(List<PropertyInfo> *out_list) const {
	if (hide_options) {
		return;
	}
	const Ref<ResourceImporterScene> importer = SceneImportSettingsDialog::get_singleton()->get_resource_importer_scene();
	for (const ResourceImporter::ImportOption &E : options) {
		if (_is_option_shown(importer, E.option.name)) {
			PropertyInfo option = E.option;
			handle_special_properties(option);
			out_list->push_back(option);
		}
	}
}

void SceneImportSettingsData::handle_special_properties(PropertyInfo &out_option) const {
	RETURN_IF_NULL(settings);
	if (out_option.name == "rest_pose/load_pose") {
		_forget_unused_library();
	}
	if (out_option.name == "rest_pose/selected_animation") {
		_offer_animations(out_option);
	}
}

// A library picked while it was the pose source must not linger in the saved settings.
void SceneImportSettingsData::_forget_unused_library() const {
	const bool uses_library = settings->has("rest_pose/load_pose") && int((*settings)["rest_pose/load_pose"]) == 2;
	if (!uses_library && settings->has("rest_pose/external_animation_library")) {
		(*settings)["rest_pose/external_animation_library"] = Variant();
	}
}

void SceneImportSettingsData::_offer_animations(PropertyInfo &out_option) const {
	if (!settings->has("rest_pose/load_pose")) {
		return;
	}
	const int source = (*settings)["rest_pose/load_pose"];
	String hint_string;
	// Names that are picked automatically when only one of them exists.
	Vector<String> names;
	if (source == 1) {
		names = animation_list;
		hint_string = String(",").join(names);
	} else if (source == 2) {
		Object *external = nullptr;
		if (settings->has("rest_pose/external_animation_library")) {
			external = (*settings)["rest_pose/external_animation_library"];
		}
		const Ref<Animation> anim(external);
		const Ref<AnimationLibrary> library(external);
		if (anim.is_valid()) {
			hint_string = anim->get_name();
		}
		if (library.is_valid()) {
			names = _get_library_animation_names(library);
			for (const String &name : names) {
				// The leading comma leaves an empty choice to fall back on.
				hint_string += "," + name;
			}
		}
	}
	if (names.size() == 1) {
		(*settings)["rest_pose/selected_animation"] = names[0];
	}
	out_option.hint = PROPERTY_HINT_ENUM;
	out_option.hint_string = hint_string;
}

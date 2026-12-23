/**************************************************************************/
/*  scene_import_settings_save_paths.cpp                                  */

#include "core/io/file_access.h"
#include "core/io/resource_saver.h"
#include "editor/editor_node.h"
#include "editor/import/spatial/scene_import_settings.h"
#include "editor/import/spatial/scene_import_settings_data.h"
#include "editor/widgets/editor_file_dialog.h"

// What the save path window says about one kind of resource.
struct SceneImportSettingsDialog::SaveTexts {
	StringName icon;
	// The setting that is on once the resource already lives in its own file.
	String done_key;
	String done_status;
	String done_tooltip;
	String replace_tooltip;
	String create_status;
	String no_id_tooltip;
};

struct SceneImportSettingsDialog::SaveCandidate {
	String id;
	String name;
	const HashMap<StringName, Variant> &settings;
	bool has_import_id = true;
};

void SceneImportSettingsDialog::_menu_callback(int in_id_arg) {
	// Materials default to text so that they can be read and merged. Meshes and animations default to binary.
	switch (in_id_arg) {
		case ACTION_EXTRACT_MATERIALS: {
			save_path->set_title(TTR("Select folder to extract material resources"));
			external_extension_type->select(0);
		} break;
		case ACTION_CHOOSE_MESH_SAVE_PATHS: {
			save_path->set_title(TTR("Select folder where mesh resources will save on import"));
			external_extension_type->select(1);
		} break;
		case ACTION_CHOOSE_ANIMATION_SAVE_PATHS: {
			save_path->set_title(TTR("Select folder where animations will save on import"));
			external_extension_type->select(1);
		} break;
	}
	save_path->set_current_dir(base_path.get_base_dir());
	current_action = in_id_arg;
	save_path->popup_centered_ratio();
}

void SceneImportSettingsDialog::_save_dir_callback(const String &in_path) {
	external_path_tree->clear();
	TreeItem *root = external_path_tree->create_item();
	save_path_items.clear();

	switch (current_action) {
		case ACTION_EXTRACT_MATERIALS: {
			_list_materials(root, in_path);
		} break;
		case ACTION_CHOOSE_MESH_SAVE_PATHS: {
			_list_meshes(root, in_path);
		} break;
		case ACTION_CHOOSE_ANIMATION_SAVE_PATHS: {
			_list_animations(root, in_path);
		} break;
	}

	external_paths->popup_centered_ratio();
}

void SceneImportSettingsDialog::_list_materials(TreeItem *in_root, const String &in_dir) {
	const SaveTexts texts = {
		CACHED_NAME("StandardMaterial3D"),
		"use_external/enabled",
		TTR("Already External"),
		TTR("This material already references an external file, no action will be taken.\nDisable the external property for it to be extracted again."),
		TTR("Existing file with the same name will be replaced."),
		TTR("Will create new file"),
		TTR("Material has no name nor any other way to identify on re-import.\nPlease name it or ensure it is exported with an unique ID."),
	};
	for (const KeyValue<String, MaterialData> &E : material_map) {
		const MaterialData &md = E.value;
		_add_save_row(in_root, { E.key, md.material_node->get_text(0), md.settings, md.has_import_id }, texts, in_dir);
	}
	external_paths->set_title(TTR("Extract Materials to Resource Files"));
	external_paths->set_ok_button_text(TTR("Extract"));
}

void SceneImportSettingsDialog::_list_meshes(TreeItem *in_root, const String &in_dir) {
	const SaveTexts texts = {
		CACHED_NAME("MeshItem"),
		"save_to_file/enabled",
		TTR("Already Saving"),
		TTR("This mesh already saves to an external resource, no action will be taken."),
		TTR("Existing file with the same name will be replaced on import."),
		TTR("Will save to new file"),
		TTR("Mesh has no name nor any other way to identify on re-import.\nPlease name it or ensure it is exported with an unique ID."),
	};
	for (const KeyValue<String, MeshData> &E : mesh_map) {
		const MeshData &md = E.value;
		// An unnamed mesh has a second entry that only the Scene tab knows about.
		if (md.mesh_node == nullptr) {
			continue;
		}
		_add_save_row(in_root, { E.key, md.mesh_node->get_text(0), md.settings, md.has_import_id }, texts, in_dir);
	}
	external_paths->set_title(TTR("Set paths to save meshes as resource files on Reimport"));
	external_paths->set_ok_button_text(TTR("Set Paths"));
}

void SceneImportSettingsDialog::_list_animations(TreeItem *in_root, const String &in_dir) {
	// Every animation has a name, so there is no text for a missing id.
	const SaveTexts texts = {
		CACHED_NAME("Animation"),
		"save_to_file/enabled",
		TTR("Already Saving"),
		TTR("This animation already saves to an external resource, no action will be taken."),
		TTR("Existing file with the same name will be replaced on import."),
		TTR("Will save to new file"),
		String(),
	};
	for (const KeyValue<String, AnimationData> &E : animation_map) {
		const AnimationData &ad = E.value;
		_add_save_row(in_root, { E.key, ad.scene_node->get_text(0), ad.settings }, texts, in_dir);
	}
	external_paths->set_title(TTR("Set paths to save animations as resource files on Reimport"));
	external_paths->set_ok_button_text(TTR("Set Paths"));
}

void SceneImportSettingsDialog::_add_save_row(TreeItem *in_root, const SaveCandidate &in_candidate, const SaveTexts &in_texts, const String &in_dir) {
	TreeItem *item = external_path_tree->create_item(in_root);
	item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
	item->set_icon(0, get_editor_theme_icon(in_texts.icon));
	item->set_text(0, in_candidate.name);
	save_path_items.push_back(item);

	if (!in_candidate.has_import_id) {
		item->set_text(2, TTR("No import ID"));
		item->set_tooltip_text(2, in_texts.no_id_tooltip);
		item->set_icon(2, get_editor_theme_icon(CACHED_NAME("StatusError")));
		return;
	}
	const Variant *done = in_candidate.settings.getptr(in_texts.done_key);
	if (done && bool(*done)) {
		item->set_text(2, in_texts.done_status);
		item->set_tooltip_text(2, in_texts.done_tooltip);
		return;
	}

	// Only rows that can be acted on get a check box, a path and a browse button.
	item->set_metadata(0, in_candidate.id);
	item->set_editable(0, true);
	item->set_checked(0, true);
	const String extension = external_extension_type->get_selected() == 0 ? ".ores" : ".oresb";
	const String path = in_dir.path_join(in_candidate.name.validate_filename()) + extension;
	item->set_text(1, path);
	_show_file_status(item, path, in_texts.replace_tooltip, in_texts.create_status);
	item->add_button(1, get_editor_theme_icon(CACHED_NAME("Folder")));
}

void SceneImportSettingsDialog::_show_file_status(TreeItem *in_item, const String &in_path, const String &in_replace_tooltip, const String &in_create_status) {
	const bool exists = FileAccess::exists(in_path);
	in_item->set_text(2, exists ? TTR("Warning: File exists") : in_create_status);
	if (exists) {
		in_item->set_tooltip_text(2, in_replace_tooltip);
	}
	in_item->set_icon(2, get_editor_theme_icon(exists ? CACHED_NAME("StatusWarning") : CACHED_NAME("StatusSuccess")));
}

void SceneImportSettingsDialog::_save_path_changed(const String &in_path) {
	save_path_item->set_text(1, in_path);
	_show_file_status(save_path_item, in_path, TTR("Existing file with the same name will be replaced."), TTR("Will create new file"));
}

void SceneImportSettingsDialog::_browse_save_callback(Object *in_item, int in_column, int in_id_arg, MouseButton in_button) {
	if (in_button != MouseButton::LEFT) {
		return;
	}
	save_path_item = Object::cast_to<TreeItem>(in_item);
	item_save_path->set_current_file(save_path_item->get_text(1));
	item_save_path->popup_centered_ratio();
}

void SceneImportSettingsDialog::_extract_material(MaterialData &io_material, const String &in_path) {
	const Error err = ResourceSaver::save(io_material.material, in_path);
	if (err != OK) {
		EditorNode::get_singleton()->add_io_error(TTR("Can't make material external to file, write error:") + "\n\t" + in_path);
		return;
	}
	io_material.settings["use_external/enabled"] = true;
	io_material.settings["use_external/path"] = ResourceUID::path_to_uid(in_path);
	io_material.settings["use_external/fallback_path"] = in_path;
}

// The importer writes the file later. The path is kept beside the uid for when the uid is unknown.
static void _set_save_to_file(HashMap<StringName, Variant> &io_settings, const String &in_uid_path, const String &in_path) {
	io_settings["save_to_file/enabled"] = true;
	io_settings["save_to_file/path"] = in_uid_path;
	io_settings["save_to_file/fallback_path"] = in_path;
}

void SceneImportSettingsDialog::_save_dir_confirm() {
	for (TreeItem *item : save_path_items) {
		if (!item->is_checked(0)) {
			continue;
		}
		String path = item->get_text(1);
		const String uid_path = path;
		if (path.begins_with("uid://")) {
			path = ResourceUID::uid_to_path(uid_path);
		}
		if (!path.is_resource_file()) {
			continue;
		}

		const String id = item->get_metadata(0);
		switch (current_action) {
			case ACTION_EXTRACT_MATERIALS: {
				CONTINUE_IF(!material_map.has(id));
				_extract_material(material_map[id], path);
			} break;
			case ACTION_CHOOSE_MESH_SAVE_PATHS: {
				CONTINUE_IF(!mesh_map.has(id));
				_set_save_to_file(mesh_map[id].settings, uid_path, path);
			} break;
			case ACTION_CHOOSE_ANIMATION_SAVE_PATHS: {
				CONTINUE_IF(!animation_map.has(id));
				_set_save_to_file(animation_map[id].settings, uid_path, path);
			} break;
		}
	}

	// Extracting has already written files, so the scene is reimported to point at them at once.
	if (current_action == ACTION_EXTRACT_MATERIALS) {
		_re_import();
		open_settings(base_path);
	} else {
		scene_import_settings_data->notify_property_list_changed();
	}
}

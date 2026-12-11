/**************************************************************************/
/*  scene_import_settings_select.cpp                                      */

#include "editor/import/spatial/scene_import_settings.h"
#include "editor/import/spatial/scene_import_settings_data.h"
#include "editor/inspector/editor_inspector.h"
#include "scene/animation/animation_player.h"

// Selecting the other tabs' rows for the same thing keeps the three trees in step.
static void _reveal_row(Tree *in_tree, TreeItem *in_item) {
	// An unnamed mesh has a row in only one of the tabs.
	if (!in_item) {
		return;
	}
	in_item->uncollapse_tree();
	in_item->select(0);
	in_tree->ensure_cursor_is_visible();
}

bool SceneImportSettingsDialog::_get_current(const StringName &in_name_arg, Variant &out_ret) const {
	if (scene_import_settings_data->_get(in_name_arg, out_ret)) {
		return true;
	}
	const Variant *found = defaults.getptr(in_name_arg);
	if (!found) {
		return false;
	}
	out_ret = *found;
	return true;
}

void SceneImportSettingsDialog::_set_default(const StringName &in_name_arg, const Variant &in_value) {
	defaults[in_name_arg] = in_value;
	scene_import_settings_data->defaults[in_name_arg] = in_value;
	scene_import_settings_data->_set(in_name_arg, in_value);
}

bool SceneImportSettingsDialog::_extracts_materials() const {
	Variant value;
	return _get_current("materials/extract", value) && (int)value != 0;
}

String SceneImportSettingsDialog::_get_extract_dir() const {
	Variant value;
	if (_get_current("materials/extract_path", value) && !String(value).is_empty()) {
		return value;
	}
	return base_path.get_base_dir();
}

String SceneImportSettingsDialog::_get_extract_extension() const {
	Variant value;
	return ResourceImporterScene::material_extension[_get_current("materials/extract_format", value) ? (int)value : 0];
}

void SceneImportSettingsDialog::_tree_selected(Tree *in_tree) {
	if (selecting) {
		return;
	}
	const TreeItem *item = in_tree->get_selected();
	_select(in_tree, item->get_meta("type"), item->get_meta("import_id"));
}

void SceneImportSettingsDialog::_select(Tree *in_from, const String &in_type_arg, const String &in_id_arg) {
	// Stops the rows selected below from selecting all over again.
	selecting = true;
	scene_import_settings_data->hide_options = false;
	bones_mesh_preview->hide();

	if (in_type_arg == "Entity") {
		_select_node(in_id_arg);
	} else if (in_type_arg == "Animation") {
		_select_animation(in_id_arg);
	} else if (in_type_arg == "Mesh") {
		_select_mesh(in_from, in_id_arg);
	} else if (in_type_arg == "Material") {
		_select_material(in_from, in_id_arg);
	}

	selected_type = in_type_arg;
	selected_id = in_id_arg;
	selecting = false;

	_update_camera();
	_show_options();
}

void SceneImportSettingsDialog::_select_node(const String &in_id) {
	node_selected->hide();
	mesh_preview->hide();
	_reset_animation();
	_set_scene_visible(true);
	material_tree->deselect_all();
	mesh_tree->deselect_all();

	NodeData &nd = node_map[in_id];
	MeshInstance3D *mesh_node = Object::cast_to<MeshInstance3D>(nd.node);
	_show_selection_box(mesh_node);

	SceneImportSettingsData *settings_data = scene_import_settings_data;
	if (nd.node == scene) {
		settings_data->settings = &defaults;
		settings_data->category = ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_MAX;
		return;
	}

	settings_data->settings = &nd.settings;
	// Only whole scenes offer node generation, and only scenes and animation libraries offer the rest.
	const String import_type = _resource_importer_scene->get_scene_import_type();
	const bool hides_node_options = import_type != "Prefab";
	const bool hides_animation_options = hides_node_options && import_type != "AnimationLibrary";

	if (mesh_node) {
		settings_data->category = ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE;
		settings_data->hide_options = hides_node_options;
	} else if (Object::cast_to<AnimationPlayer>(nd.node)) {
		settings_data->category = ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE;
		settings_data->hide_options = hides_animation_options;
	} else if (Object::cast_to<Skeleton3D>(nd.node)) {
		settings_data->category = ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE;
		settings_data->hide_options = hides_animation_options;
		bones_mesh_preview->show();
	} else {
		settings_data->category = ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_NODE;
		settings_data->hide_options = hides_node_options;
	}
}

void SceneImportSettingsDialog::_select_animation(const String &in_id) {
	node_selected->hide();
	mesh_preview->hide();
	_reset_animation(in_id);
	_set_scene_visible(true);
	material_tree->deselect_all();
	mesh_tree->deselect_all();

	const String import_type = _resource_importer_scene->get_scene_import_type();
	scene_import_settings_data->settings = &animation_map[in_id].settings;
	scene_import_settings_data->category = ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_ANIMATION;
	scene_import_settings_data->hide_options = import_type != "Prefab" && import_type != "AnimationLibrary";

	_animation_update_skeleton_visibility();
}

void SceneImportSettingsDialog::_select_mesh(Tree *in_from, const String &in_id) {
	node_selected->hide();
	_set_scene_visible(false);

	MeshData &md = mesh_map[in_id];
	if (md.mesh_node != nullptr) {
		if (in_from != mesh_tree) {
			_reveal_row(mesh_tree, md.mesh_node);
		}
		if (in_from != scene_tree) {
			_reveal_row(scene_tree, md.scene_node);
		}
	}

	mesh_preview->set_mesh(md.mesh);
	mesh_preview->show();
	_reset_animation();
	material_tree->deselect_all();

	scene_import_settings_data->settings = &md.settings;
	scene_import_settings_data->category = ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_MESH;
}

void SceneImportSettingsDialog::_select_material(Tree *in_from, const String &in_id) {
	node_selected->hide();
	_set_scene_visible(false);
	mesh_preview->show();
	_reset_animation();

	MaterialData &md = material_map[in_id];
	// Materials are previewed on a ball.
	material_preview->set_material(md.material);
	mesh_preview->set_mesh(material_preview);

	if (in_from != mesh_tree) {
		_reveal_row(mesh_tree, md.mesh_node);
	}
	if (in_from != scene_tree) {
		_reveal_row(scene_tree, md.scene_node);
	}
	if (in_from != material_tree) {
		_reveal_row(material_tree, md.material_node);
	}

	scene_import_settings_data->settings = &md.settings;
	scene_import_settings_data->category = ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_MATERIAL;
}

// Outlines the picked mesh.
void SceneImportSettingsDialog::_show_selection_box(MeshInstance3D *in_mesh_node) {
	if (!in_mesh_node) {
		return;
	}
	const Ref<Mesh> base_mesh = in_mesh_node->get_mesh();
	if (base_mesh.is_null()) {
		return;
	}
	const AABB aabb = base_mesh->get_aabb();
	Transform3D box;
	box.basis.scale(aabb.size);
	box.origin = aabb.position;
	node_selected->set_transform(in_mesh_node->get_global_transform() * box);
	node_selected->show();
}

void SceneImportSettingsDialog::_set_scene_visible(bool in_visible) {
	Entity3D *root = Object::cast_to<Entity3D>(scene);
	if (root) {
		root->set_visible(in_visible);
	}
}

void SceneImportSettingsDialog::_show_options() {
	SceneImportSettingsData *settings_data = scene_import_settings_data;
	List<ResourceImporter::ImportOption> options;
	if (settings_data->category == ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_MAX) {
		_resource_importer_scene->get_import_options(base_path, &options);
	} else {
		_resource_importer_scene->get_internal_import_options(settings_data->category, &options);
	}
	settings_data->_load_options(options);
	inspector->edit(settings_data);
	settings_data->notify_property_list_changed();
}

void SceneImportSettingsDialog::_inspector_property_edited(const String &in_name_arg) {
	if (in_name_arg == "settings/loop_mode") {
		if (!animation_map.has(selected_id)) {
			return;
		}
		const Variant *chosen = animation_map[selected_id].settings.getptr(in_name_arg);
		animation_loop_mode = chosen ? static_cast<Animation::LoopMode>((int)*chosen) : Animation::LoopMode::LOOP_NONE;
	}
	if (in_name_arg == "use_external/enabled" || in_name_arg == "use_external/path" || in_name_arg == "use_external/fallback_path") {
		_stop_extraction_if_overridden();
	}
}

// Extracting again would undo a choice made by hand for one material, so it is turned off.
void SceneImportSettingsDialog::_stop_extraction_if_overridden() {
	HashMap<StringName, Variant> &chosen = material_map[selected_id].settings;
	String kept_path = chosen.has("use_external/path") ? (String)chosen["use_external/path"] : String();
	if (kept_path.begins_with("uid://")) {
		kept_path = ResourceUID::uid_to_path(kept_path);
	}
	const String extract_path = _get_extract_dir().path_join(selected_id.validate_filename() + _get_extract_extension());

	const bool still_extracted = chosen.has("use_external/enabled") && (bool)chosen["use_external/enabled"] && kept_path == extract_path;
	if (still_extracted) {
		return;
	}
	if (_extracts_materials()) {
		print_line("Material settings changed, automatic material extraction disabled.");
	}
	_set_default("materials/extract", 0);
}

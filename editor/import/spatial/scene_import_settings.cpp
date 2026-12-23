/**************************************************************************/
/*  scene_import_settings.cpp                                             */

#include "scene_import_settings.h"

#include "core/io/config_file.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/import/spatial/scene_import_settings_data.h"
#include "editor/inspector/editor_inspector.h"
#include "scene/animation/animation_player.h"
#include "scene/stage/timer.h"

SceneImportSettingsDialog *SceneImportSettingsDialog::singleton = nullptr;

SceneImportSettingsDialog *SceneImportSettingsDialog::get_singleton() {
	return singleton;
}

Entity *SceneImportSettingsDialog::get_selected_node() {
	if (selected_id.is_empty()) {
		return nullptr;
	}
	return node_map[selected_id].node;
}

void SceneImportSettingsDialog::request_generate_collider() {
	generate_collider = true;
}

void SceneImportSettingsDialog::update_view() {
	update_view_timer->start();
}

void SceneImportSettingsDialog::open_settings(const String &in_path, const String &in_scene_import_type) {
	_close_scene();
	scene_import_settings_data->settings = nullptr;
	scene_import_settings_data->path = in_path;
	_limit_to_import_type(in_scene_import_type);
	base_path = in_path;
	_reset_state();
	_load_saved_settings(in_path);
	_pre_import(in_path, in_scene_import_type);
	if (scene == nullptr) {
		EditorNode::get_singleton()->show_warning(TTR("Error opening scene"));
		return;
	}
	_present_scene();
}

void SceneImportSettingsDialog::_close_scene() {
	if (!scene) {
		return;
	}
	_cleanup();
	heap_delete(scene);
	scene = nullptr;
}

void SceneImportSettingsDialog::_limit_to_import_type(const String &in_type) {
	// An animation library keeps no meshes or materials.
	const bool no_meshes = in_type == "AnimationLibrary";
	data_mode->set_tab_hidden(1, no_meshes);
	data_mode->set_tab_hidden(2, no_meshes);
	if (no_meshes) {
		data_mode->set_current_tab(0);
	}

	const bool saves_meshes = in_type == "Prefab" || in_type == "MeshLibrary";
	_set_action_enabled(ACTION_EXTRACT_MATERIALS, saves_meshes);
	_set_action_enabled(ACTION_CHOOSE_MESH_SAVE_PATHS, saves_meshes);
	const bool saves_animations = in_type == "Prefab" || in_type == "AnimationLibrary";
	_set_action_enabled(ACTION_CHOOSE_ANIMATION_SAVE_PATHS, saves_animations);
}

void SceneImportSettingsDialog::_set_action_enabled(Actions in_action, bool in_enabled) {
	PopupMenu *popup = action_menu->get_popup();
	popup->set_item_disabled(popup->get_item_index(in_action), !in_enabled);
}

// Nothing learned about the last file applies to the next one.
void SceneImportSettingsDialog::_reset_state() {
	mesh_set.clear();
	animation_map.clear();
	material_map.clear();
	unnamed_material_name_map.clear();
	mesh_map.clear();
	node_map.clear();
	defaults.clear();
	mesh_preview->hide();
	selected_id = "";
	selected_type = "";
	orbit = PreviewView();
}

void SceneImportSettingsDialog::_load_saved_settings(const String &in_path) {
	base_subresource_settings.clear();

	Ref<ConfigFile> config;
	config.instantiate();
	if (config->load(in_path + ".import") != OK) {
		return;
	}
	for (const String &key : config->get_section_keys("params")) {
		const Variant value = config->get_value("params", key);
		if (key == "_subresources") {
			base_subresource_settings = value;
		} else {
			defaults[key] = value;
		}
	}
}

void SceneImportSettingsDialog::_pre_import(const String &in_path, const String &in_scene_import_type) {
	// A prefab import keeps everything in the file, so all of it can be browsed.
	_resource_importer_scene->set_scene_import_type("Prefab");
	scene = _resource_importer_scene->pre_import(in_path, defaults);
	_resource_importer_scene->set_scene_import_type(in_scene_import_type);
}

void SceneImportSettingsDialog::_present_scene() {
	first_aabb = true;
	_update_scene();
	base_viewport->add_child(scene);
	inspector->edit(nullptr);

	// Nothing with a size was found, so frame a small box instead.
	if (first_aabb) {
		contents_aabb = AABB(Vector3(-1, -1, -1), Vector3(2, 2, 2));
		first_aabb = false;
	}

	previous_import_as_skeleton = _read_flag("nodes/import_as_skeleton_bones", previous_import_as_skeleton);
	previous_rest_as_reset = _read_flag("animation/import_rest_as_RESET", previous_rest_as_reset);

	popup_centered_ratio();
	_update_view_gizmos();
	_update_camera();
	scene_tree->get_root()->select(0);
	set_title(vformat(TTR("Advanced Import Settings for %s '%s'"), _resource_importer_scene->get_visible_name(), base_path.get_file()));
}

// Only entries with changed settings are saved, and empty sections are left out.
template <typename T>
static void _add_subresource_section(Dictionary &io_subresources, const String &in_section, const HashMap<String, T> &in_entries) {
	Dictionary section;
	for (const KeyValue<String, T> &E : in_entries) {
		if (E.value.settings.is_empty()) {
			continue;
		}
		Dictionary changed;
		for (const KeyValue<StringName, Variant> &F : E.value.settings) {
			changed[String(F.key)] = F.value;
		}
		section[E.key] = changed;
	}
	if (!section.is_empty()) {
		io_subresources[in_section] = section;
	}
}

void SceneImportSettingsDialog::_re_import() {
	HashMap<StringName, Variant> main_settings(scene_import_settings_data->current);
	main_settings.erase("_subresources");

	// The order here is the order of the sections in the import file.
	Dictionary subresources;
	_add_subresource_section(subresources, "nodes", node_map);
	_add_subresource_section(subresources, "materials", material_map);
	_add_subresource_section(subresources, "meshes", mesh_map);
	_add_subresource_section(subresources, "animations", animation_map);
	main_settings["_subresources"] = subresources;

	// The reimport frees the preview scene, so drop every pointer into it first.
	_cleanup();
	EditorFileSystem::get_singleton()->reimport_file_with_custom_parameters(base_path, _resource_importer_scene->get_importer_name(), main_settings);
}

void SceneImportSettingsDialog::_cleanup() {
	skeletons.clear();
	if (animation_player != nullptr) {
		animation_player->disconnect(SCENE_NAME(animation_finished), member_callable(this, &SceneImportSettingsDialog::_animation_finished));
		animation_player = nullptr;
	}
	set_frame_enabled(false);
}

void SceneImportSettingsDialog::_update_theme_item_cache() {
	ConfirmationDialog::_update_theme_item_cache();
	theme_cache.light_1_icon = get_editor_theme_icon(CACHED_NAME("MaterialPreviewLight1"));
	theme_cache.light_2_icon = get_editor_theme_icon(CACHED_NAME("MaterialPreviewLight2"));
	theme_cache.rotate_icon = get_editor_theme_icon(CACHED_NAME("PreviewRotate"));
}

void SceneImportSettingsDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			connect(SCENE_NAME(confirmed), member_callable(this, &SceneImportSettingsDialog::_re_import));
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_show_play_state(animation_player != nullptr && animation_player->is_playing());
			animation_stop_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Stop")));
			animation_toggle_skeleton_visibility->set_button_icon(get_editor_theme_icon(CACHED_NAME("SkeletonPreview")));
			light_1_switch->set_button_icon(theme_cache.light_1_icon);
			light_2_switch->set_button_icon(theme_cache.light_2_icon);
			light_rotate_switch->set_button_icon(theme_cache.rotate_icon);
		} break;

		case NOTIFICATION_FRAME: {
			if (animation_player != nullptr) {
				animation_slider->set_value_no_signal(animation_player->get_current_animation_position() / animation_player->get_current_animation_length());
			}
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_visible()) {
				_cleanup();
			}
		} break;
	}
}

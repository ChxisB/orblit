/**************************************************************************/
/*  editor_node_file_changes.cpp                                          */

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/docks/dock_tab_container.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/project_upgrade/project_upgrade_tool.h"
#include "editor/scene/editor_scene_tabs.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/stage/stage.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/tree.h"
#include "systems/rendering/rendering_system.h"

namespace {

bool is_spinner_enabled() {
	if (RS::get_singleton()->canvas_item_get_debug_redraw()) {
		return false;
	}
	const int mode = GET_EDITOR_SETTING("interface/editor/appearance/show_update_spinner");
#ifdef DEV_ENABLED
	// Setting 0 means "on in development builds only".
	return mode == 0 || mode == 1;
#else
	return mode == 1;
#endif
}

bool is_newer_on_disk(const String &in_path, uint64_t in_known_time) {
	return FileAccess::get_modified_time(in_path) > in_known_time;
}

// A resource is reloaded from its file when nothing else, such as an import, owns its contents.
bool should_reload_from_file(const Ref<Resource> &in_resource) {
	if (in_resource.is_null() || !in_resource->editor_can_reload_from_file()) {
		return false;
	}
	const String path = in_resource->get_path();
	if (!path.is_resource_file() && !path.is_absolute_path()) {
		return false;
	}
	return FileAccess::exists(path) && in_resource->get_import_path().is_empty();
}

// Screen readers need a start point. The stage dock when it shows, otherwise the tab bar that holds it.
void focus_stage_dock_for_accessibility() {
	StageDock *dock = StageDock::get_singleton();
	if (dock->is_visible_in_stage()) {
		dock->get_tree_editor()->get_scene_tree()->grab_focus();
	} else if (auto *tabs = dock->get_parent_container()) {
		tabs->get_tab_bar()->grab_focus();
	}
}

} //namespace

void EditorNode::_update_update_spinner() {
	update_spinner->set_visible(is_spinner_enabled());

	const bool update_continuously = GET_EDITOR_SETTING("interface/editor/display/update_continuously");
	OS::get_singleton()->set_low_processor_usage_mode(!update_continuously);
	if (!update_spinner->is_visible()) {
		return;
	}

	PopupMenu *popup = update_spinner->get_popup();
	popup->set_item_checked(popup->get_item_index(SPINNER_UPDATE_CONTINUOUSLY), update_continuously);
	popup->set_item_checked(popup->get_item_index(SPINNER_UPDATE_WHEN_CHANGED), !update_continuously);

	if (!update_continuously) {
		update_spinner->set_tooltip_text(TTRC("Spins when the editor window redraws."));
		update_spinner->set_self_modulate(Color(1, 1, 1));
		return;
	}
	update_spinner->set_tooltip_text(TTRC("Spins when the editor window redraws.\nUpdate Continuously is enabled, which can increase power usage. Click to disable it."));

	// Continuous updates are for troubleshooting, so the spinner turns red. Icons are not pure white on a dark
	// theme and are dark on a light one, so the tint is pushed past 1 to still read as red.
	const float boost = EditorThemeManager::is_dark_icon_and_font() ? 1.1f : 4.25f;
	update_spinner->set_self_modulate(theme->get_color(CACHED_NAME("error_color"), EditorStringName(Editor)) * Color(boost, boost, boost));
}

void EditorNode::_execute_upgrades() {
	if (!run_project_upgrade_tool) {
		return;
	}
	run_project_upgrade_tool = false;
	// A second scan imports the files that the upgrade changed.
	project_upgrade_tool->connect(project_upgrade_tool->UPGRADE_FINISHED, member_callable(EditorFileSystem::get_singleton(), &EditorFileSystem::scan), CONNECT_ONE_SHOT);
	project_upgrade_tool->finish_upgrade();
}

void EditorNode::_resources_changed(const Vector<String> &in_resources) {
	List<Ref<Resource>> to_reload;
	for (const String &path : in_resources) {
		const Ref<Resource> resource = ResourceCache::get_ref(path);
		if (should_reload_from_file(resource)) {
			to_reload.push_back(resource);
		}
	}
	// Reloading can change the cache, so it happens after the whole list is checked.
	for (const Ref<Resource> &resource : to_reload) {
		resource->reload_from_file();
	}
}

void EditorNode::_resources_reimporting(const Vector<String> &in_resources) {
	// The modified properties of every node are copied into `scenes_modification_table` before the import. A mesh
	// of an inherited scene would otherwise show up as modified afterwards, and the old mesh would be copied back
	// over the new one.
	scenes_modification_table.clear();
	scenes_reimported.clear();
	resources_reimported.clear();

	const EditorFileSystem *file_system = EditorFileSystem::get_singleton();
	for (const String &path : in_resources) {
		// The file system already knows the type, and asking it is much faster than opening the file.
		String type = file_system->get_file_type(path);
		if (type.is_empty()) {
			type = ResourceLoader::get_resource_type(path);
		}
		(type == "Prefab" ? scenes_reimported : resources_reimported).push_back(path);
	}

	if (!scenes_reimported.is_empty()) {
		preload_reimporting_with_path_in_edited_scenes(scenes_reimported);
	}
}

void EditorNode::_resources_reimported(const Vector<String> &in_resources) {
	const int tab_before = scene_tabs->get_current_tab();

	for (const String &path : resources_reimported) {
		// A resource that is not loaded needs no reload.
		if (ResourceCache::has(path)) {
			const Ref<Resource> resource = ResourceCache::get_ref(path);
			if (resource.is_valid()) {
				resource->reload_from_file();
			}
		}
	}

	// Playing an animation while its scene is imported again can crash the editor, so it stops first.
	AnimationPlayer *player = AnimationPlayerEditor::get_singleton()->get_player();
	if (player && !scenes_reimported.is_empty()) {
		player->stop(true);
	}

	// Refreshing the current tab only when it was imported keeps the tab from taking focus without a reason.
	const bool current_tab_imported = scenes_reimported.find(editor_data.get_scene_path(tab_before)) != nullptr;
	for (const String &scene_path : scenes_reimported) {
		if (editor_data.get_edited_scene_from_path(scene_path) != -1) {
			reload_scene(scene_path);
		}
	}
	reload_instances_with_path_in_edited_scenes();

	scenes_modification_table.clear();
	scenes_reimported.clear();
	resources_reimported.clear();
	if (current_tab_imported) {
		_set_current_scene_nocheck(tab_before);
	}
}

void EditorNode::_sources_changed(bool in_exist) {
	if (!waiting_for_first_scan) {
		return;
	}
	waiting_for_first_scan = false;
	OS::get_singleton()->benchmark_end_measure("Editor", "First Scan");

	for (const String &argument : OS::get_singleton()->get_cmdline_args()) {
		if (argument == "--run-upgrade-tool") {
			project_upgrade_tool->prepare_upgrade();
			return;
		}
	}

	// Textures could not load before the scan, so the global shader variables load again now.
	RenderingSystem::get_singleton()->global_shader_parameters_load_settings(true);
	_load_editor_layout();

	if (!defer_load_scene.is_empty()) {
		OS::get_singleton()->benchmark_begin_measure("Editor", "Load Scene");
		open_scene(defer_load_scene);
		defer_load_scene = "";
		OS::get_singleton()->benchmark_end_measure("Editor", "Load Scene");
		OS::get_singleton()->benchmark_dump();
	}

	if (!singleton->cmdline_mode) {
		EditorResourcePreview::get_singleton()->start();
	}
	if (get_stage()->is_accessibility_enabled()) {
		focus_stage_dock_for_accessibility();
	}
	get_stage()->create_timer(1.0f)->connect("timeout", member_callable(this, &EditorNode::_remove_lock_file));
}

void EditorNode::_scan_external_changes() {
	disk_changed_list->clear();
	TreeItem *list_root = disk_changed_list->create_item();
	disk_changed_list->set_hide_root(true);
	disk_changed_scenes.clear();

	const Ref<DirAccess> resources = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	for (int i = 0; i < editor_data.get_edited_scene_count(); i++) {
		const String scene_path = editor_data.get_scene_path(i);
		if (scene_path.is_empty() || !resources->file_exists(scene_path)) {
			continue;
		}
		if (is_newer_on_disk(scene_path, editor_data.get_scene_modified_time(i))) {
			disk_changed_list->create_item(list_root)->set_text(0, scene_path.get_file());
			disk_changed_scenes.insert(scene_path);
		}
	}

	ProjectSettings *project = ProjectSettings::get_singleton();
	disk_changed_project = is_newer_on_disk(project->get_resource_path().path_join("project.orblit"), project->get_last_saved_time());
	if (disk_changed_project) {
		disk_changed_list->create_item(list_root)->set_text(0, "project.orblit");
	}

	if (disk_changed_project || !disk_changed_scenes.is_empty()) {
		member_callable((Window *)disk_changed, &Window::popup_centered_ratio).call_deferred(0.3);
	}
}

void EditorNode::_resave_externally_modified_scenes(String in_str) {
	save_scene_list(disk_changed_scenes);
	if (disk_changed_project) {
		ProjectSettings::get_singleton()->save();
	}
	disk_changed->hide();
}

void EditorNode::_reload_modified_scenes() {
	const int current_scene = editor_data.get_edited_scene();
	for (int i = 0; i < editor_data.get_edited_scene_count(); i++) {
		const String scene_path = editor_data.get_scene_path(i);
		if (scene_path.is_empty() || !is_newer_on_disk(scene_path, editor_data.get_scene_modified_time(i))) {
			continue;
		}

		editor_data.set_edited_scene(i);
		_remove_edited_scene(false);
		if (open_scene(scene_path) != OK) {
			PRINT_ERROR(vformat("Failed to load scene: %s", scene_path));
		}
		editor_data.move_edited_scene_to_index(i);
	}

	_set_current_scene(current_scene);
	scene_tabs->update_scene_tabs();
	disk_changed->hide();
}

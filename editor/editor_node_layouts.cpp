/**************************************************************************/
/*  editor_node_layouts.cpp                                               */

#include "core/config/engine.h"
#include "core/io/config_file.h"
#include "core/io/file_access.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/debugger/script_editor_debugger.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_layouts_dialog.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_bottom_panel.h"
#include "editor/widgets/editor_switcher.h"
#include "editor/widgets/progress_dialog.h"
#include "scene/stage/window.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/tree.h"
#include "systems/display/display_system.h"

namespace {

const char *const NODE_SECTION = "EditorNode";
const char *const DEBUGGER_TAB_KEY = "selected_default_debugger_tab_idx";

String project_layout_path() {
	return EditorPaths::get_singleton()->get_project_settings_dir().path_join("editor_layout.cfg");
}

// Loads the file of saved layouts. A missing or unreadable file gives an empty config and the error.
Ref<ConfigFile> read_saved_layouts(Error &out_error) {
	Ref<ConfigFile> config;
	config.instantiate();
	out_error = config->load(EditorSettings::get_singleton()->get_editor_layouts_config());
	return config;
}

// The window size the user sees. Wayland reports a size in device pixels on high density displays.
Size2i get_logical_window_size(const Window *in_window) {
	Size2i size = in_window->get_size();
	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_SELF_FITTING_WINDOWS)) {
		const float scale = DisplaySystem::get_singleton()->window_get_scale(in_window->get_window_id());
		size.width /= scale;
		size.height /= scale;
	}
	return size;
}

// With no saved layout the file tree shows the project root and the favorites.
void expand_default_file_tree() {
	Tree *tree = FileSystemDock::get_singleton()->get_tree_control();
	for (const char *key : { "res://", "Favorites" }) {
		if (TreeItem *item = tree->get_item_with_metadata(key, 0)) {
			item->set_collapsed(false);
		}
	}
}

} //namespace

void EditorNode::_update_layouts_menu() {
	editor_layouts->clear();
	editor_layouts->reset_size();
	editor_layouts->add_shortcut(ED_SHORTCUT("layout/save", TTRC("Save Layout...")), LAYOUT_SAVE);
	editor_layouts->add_shortcut(ED_SHORTCUT("layout/delete", TTRC("Delete Layout...")), LAYOUT_DELETE);
	editor_layouts->add_separator();

	Error err = OK;
	const Ref<ConfigFile> layouts = read_saved_layouts(err);
	overridden_default_layout = err == OK && layouts->has_section("Default");
	editor_layouts->add_shortcut(ED_SHORTCUT("layout/default", overridden_default_layout ? TTRC("Default (Overridden)") : TTRC("Default")), LAYOUT_DEFAULT);
	if (err != OK) {
		return;
	}

	// Sections with a slash belong to a layout, such as its dock settings, and are not layouts themselves.
	for (const String &name : layouts->get_sections()) {
		if (name != "Default" && !name.contains_char('/')) {
			editor_layouts->add_item(name);
			editor_layouts->set_item_auto_translate_mode(-1, AUTO_TRANSLATE_MODE_DISABLED);
		}
	}
}

void EditorNode::_layout_menu_option(int in_id_arg) {
	if (in_id_arg == LAYOUT_SAVE || in_id_arg == LAYOUT_DELETE) {
		current_menu_option = in_id_arg;
		layout_dialog->set_save_mode_enabled(in_id_arg == LAYOUT_SAVE);
		layout_dialog->popup_centered();
		return;
	}

	Error err = OK;
	const Ref<ConfigFile> layouts = read_saved_layouts(err);
	if (in_id_arg == LAYOUT_DEFAULT) {
		// An overridden default layout takes the place of the built-in one.
		if (err == OK && layouts->has_section("Default")) {
			editor_dock_manager->load_docks_from_config(layouts, "Default");
		} else {
			bottom_panel->load_layout_from_config(default_layout, NODE_SECTION);
			editor_dock_manager->load_docks_from_config(default_layout, "docks");
		}
		_save_editor_layout();
	} else if (err == OK) {
		editor_dock_manager->load_docks_from_config(layouts, editor_layouts->get_item_text(in_id_arg));
		_save_editor_layout();
	}
}

void EditorNode::_apply_layout_save(const String &in_name) {
	if (in_name.is_empty()) {
		return;
	}

	Error err = OK;
	Ref<ConfigFile> layouts = read_saved_layouts(err);
	if (err != OK && err != ERR_FILE_CANT_OPEN && err != ERR_FILE_NOT_FOUND) {
		show_warning(TTR("An error occurred while trying to save the editor layout.\nMake sure the editor's user data path is writable."));
		return;
	}
	if (err != OK) {
		layouts.instantiate();
	}

	editor_dock_manager->save_docks_to_config(layouts, in_name);
	layouts->save(EditorSettings::get_singleton()->get_editor_layouts_config());
	layout_dialog->hide();
	_update_layouts_menu();
	if (in_name == "Default") {
		show_warning(TTR("Default editor layout overridden.\nTo restore the Default layout to its base settings, use the Delete Layout option and delete the Default layout."));
	}
}

void EditorNode::_apply_layout_delete(const String &in_name) {
	Error err = OK;
	const Ref<ConfigFile> layouts = read_saved_layouts(err);
	if (err != OK || !layouts->has_section(in_name)) {
		show_warning(TTR("Layout name not found!"));
		return;
	}

	// A layout owns its own section and the sections below it.
	for (const String &section : layouts->get_sections()) {
		if (section == in_name || section.begins_with(in_name + "/")) {
			layouts->erase_section(section);
		}
	}
	layouts->save(EditorSettings::get_singleton()->get_editor_layouts_config());
	layout_dialog->hide();
	_update_layouts_menu();
	if (in_name == "Default") {
		show_warning(TTR("Restored the Default layout to its base settings."));
	}
}

void EditorNode::_save_editor_layout() {
	if (!load_editor_layout_done) {
		return;
	}

	// An existing file is loaded first, so the sections this function does not write stay as they were.
	Ref<ConfigFile> config;
	config.instantiate();
	config->load(project_layout_path());

	editor_dock_manager->save_docks_to_config(config, "docks");
	_save_open_scenes_to_config(config);
	_save_central_editor_layout_to_config(config);
	_save_window_settings_to_config(config, "EditorWindow");
	editor_data.get_plugin_window_layout(config);
	config->save(project_layout_path());
}

void EditorNode::save_editor_layout_delayed() {
	editor_layout_save_delay_timer->start();
}

void EditorNode::_save_open_scenes_to_config(Ref<ConfigFile> in_layout) {
	PackedStringArray open_paths;
	for (int i = 0; i < editor_data.get_edited_scene_count(); i++) {
		const String path = editor_data.get_scene_path(i);
		if (!path.is_empty()) {
			open_paths.push_back(path);
		}
	}
	in_layout->set_value(NODE_SECTION, "open_scenes", open_paths);
	in_layout->set_value(NODE_SECTION, "current_scene", editor_data.get_scene_path(editor_data.get_edited_scene()));
}

void EditorNode::_load_editor_layout() {
	EditorProgress progress("loading_editor_layout", TTR("Loading editor"), 5);
	progress.step(TTR("Loading editor layout..."), 0, true);

	Ref<ConfigFile> config;
	config.instantiate();
	if (config->load(project_layout_path()) != OK) {
		expand_default_file_tree();
		if (overridden_default_layout) {
			_layout_menu_option(LAYOUT_DEFAULT);
		} else {
			progress.step(TTR("Loading docks..."), 1, true);
			bottom_panel->load_layout_from_config(default_layout, NODE_SECTION);
			editor_dock_manager->focus_dock(FileSystemDock::get_singleton());
		}
	} else {
		progress.step(TTR("Loading docks..."), 1, true);
		editor_dock_manager->load_docks_from_config(config, "docks", true);
		progress.step(TTR("Reopening scenes..."), 2, true);
		_load_open_scenes_from_config(config);
		progress.step(TTR("Loading central editor layout..."), 3, true);
		_load_central_editor_layout_from_config(config);
		progress.step(TTR("Loading plugin window layout..."), 4, true);
		editor_data.set_plugin_window_layout(config);
		progress.step(TTR("Editor layout ready."), 5, true);
	}
	load_editor_layout_done = true;
}

void EditorNode::_save_central_editor_layout_to_config(Ref<ConfigFile> in_config_file) {
	bottom_panel->save_layout_to_config(in_config_file, NODE_SECTION);
	main_screen_switcher->save_both_to_config(in_config_file, NODE_SECTION);
	const int debugger_tab = EditorDebuggerNode::get_singleton()->get_default_debugger()->get_current_debugger_tab();
	in_config_file->set_value(NODE_SECTION, DEBUGGER_TAB_KEY, debugger_tab);
}

void EditorNode::_load_central_editor_layout_from_config(Ref<ConfigFile> in_config_file) {
	bottom_panel->load_layout_from_config(in_config_file, NODE_SECTION);
	main_screen_switcher->load_both_from_config(in_config_file, NODE_SECTION);
	if (in_config_file->has_section_key(NODE_SECTION, DEBUGGER_TAB_KEY)) {
		const int debugger_tab = in_config_file->get_value(NODE_SECTION, DEBUGGER_TAB_KEY);
		EditorDebuggerNode::get_singleton()->get_default_debugger()->switch_to_debugger(debugger_tab);
	}
}

void EditorNode::_save_window_settings_to_config(Ref<ConfigFile> in_layout, const String &in_section) {
	Window *window = get_window();
	if (!window) {
		return;
	}

	in_layout->set_value(in_section, "screen", window->get_current_screen());
	switch (window->get_mode()) {
		case Window::MODE_WINDOWED:
			in_layout->set_value(in_section, "mode", "windowed");
			in_layout->set_value(in_section, "size", get_logical_window_size(window));
			break;
		case Window::MODE_FULLSCREEN:
		case Window::MODE_EXCLUSIVE_FULLSCREEN:
			in_layout->set_value(in_section, "mode", "fullscreen");
			break;
		case Window::MODE_MINIMIZED:
			// A minimized window remembers how it looked before, and only its raw size is stored.
			in_layout->set_value(in_section, "mode", was_window_windowed_last ? "windowed" : "maximized");
			if (was_window_windowed_last) {
				in_layout->set_value(in_section, "size", window->get_size());
			}
			break;
		default:
			in_layout->set_value(in_section, "mode", "maximized");
			break;
	}
	in_layout->set_value(in_section, "position", window->get_position());
}

void EditorNode::_load_open_scenes_from_config(Ref<ConfigFile> in_layout) {
	if (Engine::get_singleton()->is_recovery_mode_hint()) {
		return;
	}
	if (!bool(GET_EDITOR_SETTING("interface/scene_tabs/restore_scenes_on_load"))) {
		return;
	}
	if (!in_layout->has_section_key(NODE_SECTION, "open_scenes")) {
		return;
	}

	restoring_scenes = true;
	const PackedStringArray open_paths = in_layout->get_value(NODE_SECTION, "open_scenes");
	for (const String &path : open_paths) {
		if (FileAccess::exists(path)) {
			load_scene(path);
		}
	}

	// The tab that was current is selected again, and the first tab stands in when its scene is gone.
	const String current_path = in_layout->get_value(NODE_SECTION, "current_scene", String());
	int current_index = -1;
	for (int i = 0; i < editor_data.get_edited_scene_count() && current_index < 0; i++) {
		if (editor_data.get_scene_path(i) == current_path) {
			current_index = i;
		}
	}
	if (current_index >= 0) {
		_set_current_scene_nocheck(current_index, true);
	} else if (editor_data.get_edited_scene_count() > 0) {
		_set_current_scene_nocheck(0);
	}

	save_editor_layout_delayed();
	restoring_scenes = false;
}

bool EditorNode::has_scenes_in_session() {
	if (!bool(GET_EDITOR_SETTING("interface/scene_tabs/restore_scenes_on_load"))) {
		return false;
	}

	Ref<ConfigFile> config;
	config.instantiate();
	if (config->load(project_layout_path()) != OK) {
		return false;
	}
	if (!config->has_section_key(NODE_SECTION, "open_scenes")) {
		return false;
	}
	const Array open_paths = config->get_value(NODE_SECTION, "open_scenes");
	return !open_paths.is_empty();
}

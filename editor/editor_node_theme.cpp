/**************************************************************************/
/*  editor_node_theme.cpp                                                 */

#include "core/config/project_settings.h"
#include "core/os/keyboard.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_main_screen.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_paths.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_color_map.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/editor_bottom_panel.h"
#include "scene/resources/dpi_texture.h"
#include "scene/resources/image_texture.h"
#include "scene/stage/stage.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tab_container.h"
#include "systems/display/display_system.h"

namespace {

void set_theme_context(Entity *in_owner, Vector<Ref<Theme>> &in_themes) {
	ThemeDB *db = ThemeDB::get_singleton();
	if (ThemeContext *context = db->get_theme_context(in_owner)) {
		context->set_themes(in_themes);
	} else {
		db->create_theme_context(in_owner, in_themes);
	}
}

// Canvas items and 3D entities hide differently, so a selected entity of another kind has nothing to toggle.
Entity *find_visibility_target(Entity *in_entity) {
	Entity *canvas_item = Object::cast_to<CanvasItem>(in_entity);
	if (canvas_item && canvas_item->is_inside_stage()) {
		return canvas_item;
	}
	Entity *spatial = Object::cast_to<Entity3D>(in_entity);
	return (spatial && spatial->is_inside_stage()) ? spatial : nullptr;
}

} //namespace

void EditorNode::input(const Ref<InputEvent> &in_event) {
	// While the progress dialog is up, keys must not reach any shortcut, so the dialog acts as an exclusive popup.
	// Mouse events are caught by a full screen container in front of this node, which keeps a Cancel button usable.
	const Ref<InputEventKey> key = in_event;
	if (key.is_valid()) {
		get_stage()->get_root()->set_input_as_handled();
	}
}

void EditorNode::_toggle_selected_visibility() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Toggle Selected Node(s) Visibility"));
	for (Entity *selected : editor_selection->get_top_selected_node_list()) {
		Entity *target = find_visibility_target(selected);
		if (!target) {
			continue;
		}
		const Variant visible = target->get("visible");
		undo_redo->add_do_method(target, "set_visible", !visible);
		undo_redo->add_undo_method(target, "set_visible", visible);
	}
	undo_redo->commit_action();
}

bool EditorNode::_run_global_shortcut(const Ref<InputEvent> &in_event) {
	if (ED_IS_SHORTCUT("editor/filter_files", in_event)) {
		FileSystemDock::get_singleton()->focus_on_filter();
		return true;
	}
	if (ED_IS_SHORTCUT("editor/editor_help", in_event)) {
		emit_signal(CACHED_NAME("request_help_search"), "");
		return true;
	}
	if (ED_IS_SHORTCUT("editor/editor_next", in_event)) {
		editor_main_screen->select_next();
		return true;
	}
	if (ED_IS_SHORTCUT("editor/editor_prev", in_event)) {
		editor_main_screen->select_prev();
		return true;
	}
	if (ED_IS_SHORTCUT("editor/command_palette", in_event)) {
		_open_command_palette();
		return true;
	}
	if (ED_IS_SHORTCUT("editor/toggle_last_opened_bottom_panel", in_event)) {
		bottom_panel->toggle_last_opened_bottom_panel();
		return true;
	}
	if (ED_IS_SHORTCUT("editor/toggle_selected_nodes_visibility", in_event)) {
		_toggle_selected_visibility();
		return true;
	}
	return false;
}

void EditorNode::shortcut_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	const Ref<InputEventKey> key = in_event;
	const bool fresh_key_press = key.is_valid() && key->is_pressed() && !key->is_echo();
	if (!fresh_key_press && !Object::cast_to<InputEventShortcut>(*in_event)) {
		return;
	}

	if (_run_global_shortcut(in_event)) {
		get_stage()->get_root()->set_input_as_handled();
	}
}

void EditorNode::_update_system_menu_icons(bool in_dark_mode) {
	struct MenuIcon {
		PopupMenu *menu;
		int id;
		const char *icon;
	};

	const bool global_menu = menu_type == MENU_TYPE_GLOBAL;
#ifdef MACOS_ENABLED
	// The system menu bar takes Quit, Settings and About into the application menu, which has its own icons.
	const bool app_entries_in_window = !global_menu;
	PopupMenu *settings_owner = global_menu ? apple_menu : settings_menu;
#else
	const bool app_entries_in_window = true;
	PopupMenu *settings_owner = settings_menu;
#endif

	LocalVector<MenuIcon> icons = {
		{ file_menu, SCENE_NEW_SCENE, "CreateNewSceneFrom" },
		{ file_menu, SCENE_OPEN_SCENE, "Prefab" },
		{ file_menu, SCENE_SAVE_SCENE, "Save" },
		{ file_menu, SCENE_CLOSE, "CloseScene" },
		{ edit_menu, SCENE_UNDO, "RotateLeft" },
		{ edit_menu, SCENE_QUICK_OPEN, "Load" },
		{ project_menu, PROJECT_OPEN_SETTINGS, "ClassList" },
		{ project_menu, PROJECT_EXPORT, "ResourcePreloader" },
		{ project_menu, PROJECT_QUIT_TO_PROJECT_MANAGER, "Close" },
		{ settings_owner, EDITOR_OPEN_SETTINGS, "Tools" },
		{ help_menu, HELP_SEARCH, "HelpSearch" },
		{ help_menu, HELP_COPY_SYSTEM_INFO, "ActionCopy" },
	};
	if (app_entries_in_window) {
		icons.push_back({ file_menu, SCENE_QUIT, "Close" });
		icons.push_back({ help_menu, HELP_ABOUT, "Orblit" });
	}

	for (const MenuIcon &entry : icons) {
		entry.menu->set_item_icon(entry.menu->get_item_index(entry.id), get_editor_theme_native_menu_icon(StringName(entry.icon), global_menu, in_dark_mode));
	}
}

void EditorNode::_update_chrome_theme() {
	const DisplaySystem *display = DisplaySystem::get_singleton();
	const bool dark_mode = display->is_dark_mode_supported() && display->is_dark_mode();

	gui_base->add_theme_style_override(SCENE_NAME(panel), theme->get_stylebox(CACHED_NAME("Background"), EditorStringName(EditorStyles)));
	main_vbox->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT, Control::PRESET_MODE_MINSIZE, theme->get_constant(CACHED_NAME("window_border_margin"), EditorStringName(Editor)));
	// The header and the content sheet touch, so the rounded corners of the sheet show the header color.
	main_vbox->add_theme_constant_override("separation", 0);
	if (main_menu_button) {
		main_menu_button->set_button_icon(theme->get_icon(CACHED_NAME("TripleBar"), EditorStringName(EditorIcons)));
	}

	editor_main_screen->add_theme_style_override(SCENE_NAME(panel), theme->get_stylebox(CACHED_NAME("Content"), EditorStringName(EditorStyles)));
	bottom_panel->_theme_changed();
	distraction_free->set_button_icon(theme->get_icon(CACHED_NAME("DistractionFree"), EditorStringName(EditorIcons)));
	todo_button->set_button_icon(theme->get_icon(CACHED_NAME("ListSelect"), EditorStringName(EditorIcons)));
	assistant_button->set_button_icon(theme->get_icon(CACHED_NAME("Assistant"), EditorStringName(EditorIcons)));
	update_distraction_free_button_theme();

	_update_system_menu_icons(dark_mode);
	_update_renderer_color();
}

void EditorNode::_update_theme(bool in_skip_creation) {
	if (!in_skip_creation) {
		theme = EditorThemeManager::generate_theme(theme);
		DisplaySystem::set_early_window_clear_color_override(true, theme->get_color(CACHED_NAME("background"), EditorStringName(Editor)));
	}

	Vector<Ref<Theme>> editor_themes;
	editor_themes.push_back(theme);
	editor_themes.push_back(ThemeDB::get_singleton()->get_default_theme());
	set_theme_context(this, editor_themes);
	if (Window *window = get_window()) {
		set_theme_context(window, editor_themes);
	}

	if (CanvasItemEditor::get_singleton()->get_theme_preview() == CanvasItemEditor::THEME_PREVIEW_EDITOR) {
		update_preview_themes(CanvasItemEditor::THEME_PREVIEW_EDITOR);
	}
	_update_chrome_theme();

	const Ref<Texture2D> thumbnail_icon = gui_base->get_theme_icon(CACHED_NAME("file_thumbnail"), CACHED_NAME("FileDialog"));
	default_thumbnail.instantiate();
	default_thumbnail->set_image(thumbnail_icon->get_image());

	editor_dock_manager->update_tab_styles();
	editor_dock_manager->update_docks_menu();
	editor_dock_manager->set_tab_icon_max_width(theme->get_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor)));

#ifdef ANDROID_ENABLED
	DisplaySystem::get_singleton()->window_set_color(theme->get_color(CACHED_NAME("background"), EditorStringName(Editor)));
#endif
}

Ref<Texture2D> EditorNode::get_editor_theme_native_menu_icon(const StringName &in_name_arg, bool in_global_menu, bool in_dark_mode) const {
	const Ref<Texture2D> icon = theme->get_icon(in_name_arg, CACHED_NAME("EditorIcons"));
	const bool needs_recolor = in_global_menu && in_dark_mode != EditorThemeManager::is_dark_icon_and_font();
	const Ref<DPITexture> vector_icon = icon;
	if (!needs_recolor || vector_icon.is_null()) {
		return icon;
	}

	// Icons are drawn for the editor theme. A dark menu over a light editor keeps them as they are, and a light
	// menu over a dark editor needs the colors mapped back.
	Dictionary color_map;
	if (!in_dark_mode) {
		for (const KeyValue<Color, Color> &pair : EditorColorMap::get_color_conversion_map()) {
			color_map[pair.key] = pair.value;
		}
	}
	Ref<DPITexture> recolored = vector_icon->duplicate();
	recolored->set_color_map(color_map);
	return recolored;
}

void EditorNode::update_preview_themes(int in_mode) {
	if (!scene_root->is_inside_stage()) {
		return;
	}

	Vector<Ref<Theme>> preview_themes;
	if (in_mode == CanvasItemEditor::THEME_PREVIEW_PROJECT) {
		preview_themes.push_back(ThemeDB::get_singleton()->get_project_theme());
	} else if (in_mode == CanvasItemEditor::THEME_PREVIEW_EDITOR) {
		preview_themes.push_back(get_editor_theme());
	}
	preview_themes.push_back(ThemeDB::get_singleton()->get_default_theme());
	set_theme_context(scene_root, preview_themes);
}

bool EditorNode::_is_project_data_missing() {
	const EditorPaths *paths = EditorPaths::get_singleton();
	const String data_dir = paths->get_project_data_dir();
	const Ref<DirAccess> resources = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	if (!resources->dir_exists(data_dir)) {
		return true;
	}

	// The ignore file keeps the data folder out of the file system dock.
	const String ignore_path = data_dir.path_join(".oignore");
	if (!FileAccess::exists(ignore_path)) {
		const Ref<FileAccess> ignore_file = FileAccess::open(ignore_path, FileAccess::WRITE);
		if (ignore_file.is_valid()) {
			ignore_file->store_line("");
		} else {
			PRINT_ERROR("Failed to create file " + ignore_path.quote() + ".");
		}
	}

	const String uid_cache = ResourceUID::get_singleton()->get_cache_file();
	if (!resources->file_exists(uid_cache) && ResourceUID::get_singleton()->save_to_cache() != OK) {
		PRINT_ERROR("Failed to create file " + uid_cache.quote() + ".");
	}

	return !resources->dir_exists(paths->get_project_settings_dir()) || !resources->dir_exists(ProjectSettings::get_singleton()->get_imported_files_path());
}

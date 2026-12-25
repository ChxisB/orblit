/**************************************************************************/
/*  editor_node_main_menu.cpp                                             */

#include "core/object/callable_mp.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/version_control/version_control_editor_plugin.h"
#include "editor/widgets/editor_about.h"
#include "editor/widgets/editor_title_bar.h"
#include "scene/resources/prefab.h"
#include "scene/ui/control.h"
#include "scene/ui/menu_bar.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup_menu.h"
#include "startup/main.h"
#include "systems/display/display_system.h"

namespace {
enum class RowKind {
	ICON_SHORTCUT,
	SHORTCUT,
	ITEM,
	SEPARATOR,
};

// One line of a menu. `text` is a shortcut path, or the label of an item.
struct MenuRow {
	RowKind kind;
	const char *text;
	int id;
	const char *icon;
	bool global;
	bool allow_echo;
};

constexpr MenuRow icon_row(const char *in_icon, const char *in_shortcut, int in_id, bool in_global = false, bool in_allow_echo = false) {
	return { RowKind::ICON_SHORTCUT, in_shortcut, in_id, in_icon, in_global, in_allow_echo };
}

constexpr MenuRow shortcut_row(const char *in_shortcut, int in_id, bool in_global = false, bool in_allow_echo = false) {
	return { RowKind::SHORTCUT, in_shortcut, in_id, nullptr, in_global, in_allow_echo };
}

constexpr MenuRow item_row(const char *in_label, int in_id) {
	return { RowKind::ITEM, in_label, in_id, nullptr, false, false };
}

constexpr MenuRow separator_row() {
	return { RowKind::SEPARATOR, nullptr, -1, nullptr, false, false };
}

// Icons depend on whether the menu is native, and on the dark mode of the system.
struct IconSource {
	const EditorNode *editor;
	bool global_menu;
	bool dark_mode;

	Ref<Texture2D> operator()(const char *in_name) const {
		return editor->get_editor_theme_native_menu_icon(StringName(in_name), global_menu, dark_mode);
	}
};

template <size_t N>
void add_rows(PopupMenu *in_menu, const MenuRow (&in_rows)[N], const IconSource &in_icons) {
	for (const MenuRow &row : in_rows) {
		switch (row.kind) {
			case RowKind::ICON_SHORTCUT:
				in_menu->add_icon_shortcut(in_icons(row.icon), ED_GET_SHORTCUT(row.text), row.id, row.global, row.allow_echo);
				break;
			case RowKind::SHORTCUT:
				in_menu->add_shortcut(ED_GET_SHORTCUT(row.text), row.id, row.global, row.allow_echo);
				break;
			case RowKind::ITEM:
				in_menu->add_item(row.text, row.id);
				break;
			case RowKind::SEPARATOR:
				in_menu->add_separator();
				break;
		}
	}
}

// On macOS the app menu holds Quit, Settings and About, and the global menu bar shows them from there.
bool owned_by_app_menu(bool in_global_menu) {
#ifdef MACOS_ENABLED
	return in_global_menu;
#else
	return false;
#endif
}
} // namespace

void EditorNode::_build_file_menu(bool in_dark_mode) {
	if (!file_menu) {
		return;
	}
	file_menu->clear(false);
	const IconSource icons{ this, menu_type == MENU_TYPE_GLOBAL, in_dark_mode };

	static const MenuRow opening[] = {
		icon_row("CreateNewSceneFrom", "editor/new_scene", SCENE_NEW_SCENE),
		shortcut_row("editor/new_inherited_scene", SCENE_NEW_INHERITED_SCENE),
		icon_row("Prefab", "editor/open_scene", SCENE_OPEN_SCENE),
		shortcut_row("editor/reopen_closed_scene", SCENE_OPEN_PREV),
	};
	add_rows(file_menu, opening, icons);

	if (!recent_scenes) {
		recent_scenes = heap_new(PopupMenu);
		recent_scenes->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
		recent_scenes->connect("about_to_popup", member_callable(this, &EditorNode::_update_recent_scenes));
		recent_scenes->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorNode::_open_recent_scene));
	}
	file_menu->add_submenu_entity_item(TTRC("Open Recent"), recent_scenes, SCENE_OPEN_RECENT);

	static const MenuRow saving[] = {
		separator_row(),
		icon_row("Save", "editor/save_scene", SCENE_SAVE_SCENE),
		shortcut_row("editor/save_scene_as", SCENE_SAVE_AS_SCENE),
		shortcut_row("editor/save_all_scenes", SCENE_SAVE_ALL_SCENES),
		separator_row(),
	};
	add_rows(file_menu, saving, icons);

	if (!export_as_menu) {
		export_as_menu = heap_new(PopupMenu);
		export_as_menu->add_shortcut(ED_GET_SHORTCUT("editor/export_as_mesh_library"), FILE_EXPORT_MESH_LIBRARY);
		export_as_menu->connect("index_pressed", member_callable(this, &EditorNode::_export_as_menu_option));
	}
	file_menu->add_submenu_entity_item(TTRC("Export As..."), export_as_menu, SCENE_EXPORT_AS);

	static const MenuRow closing[] = {
		separator_row(),
		shortcut_row("editor/reload_saved_scene", SCENE_RELOAD_SAVED_SCENE),
		icon_row("CloseScene", "editor/close_scene", SCENE_CLOSE),
		shortcut_row("editor/close_all_scenes", SCENE_CLOSE_ALL),
	};
	add_rows(file_menu, closing, icons);

	static const MenuRow quitting[] = {
		separator_row(),
		icon_row("Close", "editor/file_quit", SCENE_QUIT, true),
	};
	if (!owned_by_app_menu(menu_type == MENU_TYPE_GLOBAL)) {
		add_rows(file_menu, quitting, icons);
	}
}

void EditorNode::_build_edit_menu(bool in_dark_mode) {
	if (!edit_menu) {
		return;
	}
	edit_menu->clear(false);

	static const MenuRow rows[] = {
		icon_row("RotateLeft", "ui_undo", SCENE_UNDO, false, true),
		shortcut_row("ui_redo", SCENE_REDO, false, true),
		separator_row(),
		icon_row("Load", "editor/quick_open", SCENE_QUICK_OPEN),
		shortcut_row("editor/quick_open_scene", SCENE_QUICK_OPEN_SCENE),
		shortcut_row("editor/quick_open_script", SCENE_QUICK_OPEN_SCRIPT),
		separator_row(),
		shortcut_row("editor/find_in_files", PROJECT_FIND_IN_FILES),
		shortcut_row("editor/replace_in_files", PROJECT_REPLACE_IN_FILES),
		separator_row(),
		shortcut_row("editor/command_palette", EDITOR_COMMAND_PALETTE),
	};
	add_rows(edit_menu, rows, IconSource{ this, menu_type == MENU_TYPE_GLOBAL, in_dark_mode });
}

void EditorNode::_build_project_menu(bool in_dark_mode) {
	if (!project_menu) {
		return;
	}
	project_menu->clear(false);
	const IconSource icons{ this, menu_type == MENU_TYPE_GLOBAL, in_dark_mode };

	static const MenuRow settings_rows[] = {
		icon_row("ClassList", "editor/project_settings", PROJECT_OPEN_SETTINGS),
		separator_row(),
		item_row(TTRC("Version Control"), PROJECT_VERSION_CONTROL),
	};
	add_rows(project_menu, settings_rows, icons);

	if (!vcs_actions_menu) {
		vcs_actions_menu = VersionControlEditorPlugin::get_singleton()->get_version_control_actions_panel();
		vcs_actions_menu->connect("index_pressed", member_callable(this, &EditorNode::_version_control_menu_option));
		vcs_actions_menu->add_item(TTRC("Create/Override Version Control Metadata..."), VCS_METADATA);
		vcs_actions_menu->add_item(TTRC("Version Control Settings..."), VCS_SETTINGS);
	}
	project_menu->set_item_submenu_entity(project_menu->get_item_index(PROJECT_VERSION_CONTROL), vcs_actions_menu);

	static const MenuRow export_rows[] = {
		separator_row(),
		icon_row("ResourcePreloader", "editor/export", PROJECT_EXPORT),
#ifndef WEB_ENABLED
		// The Web editor offers "Download Project Source" instead.
		item_row(TTRC("Pack Project as ZIP..."), PROJECT_PACK_AS_ZIP),
#endif
		item_row(TTRC("Setup Android Build..."), PROJECT_SETUP_ANDROID_BUILD),
#ifndef ANDROID_ENABLED
		item_row(TTRC("Open User Data Folder"), PROJECT_OPEN_USER_DATA_FOLDER),
#endif
		separator_row(),
	};
	add_rows(project_menu, export_rows, icons);

	if (!tool_menu) {
		static const MenuRow tool_rows[] = {
			shortcut_row("editor/orphan_resource_explorer", TOOLS_ORPHAN_RESOURCES),
			shortcut_row("editor/engine_compilation_configuration_editor", TOOLS_BUILD_PROFILE_MANAGER),
			shortcut_row("editor/upgrade_project", TOOLS_PROJECT_UPGRADE),
			shortcut_row("editor/clear_project_cache", TOOLS_CLEAR_PROJECT_CACHE),
		};
		tool_menu = heap_new(PopupMenu);
		tool_menu->connect("index_pressed", member_callable(this, &EditorNode::_tool_menu_option));
		add_rows(tool_menu, tool_rows, icons);
	}
	project_menu->add_submenu_entity_item(TTRC("Tools"), tool_menu);

	static const MenuRow leaving[] = {
		separator_row(),
#ifdef WEB_ENABLED
		icon_row("Download", "editor/download_project_source", PROJECT_DOWNLOAD_SOURCE),
#endif
		shortcut_row("editor/reload_current_project", PROJECT_RELOAD_CURRENT_PROJECT),
		icon_row("Close", "editor/quit_to_project_list", PROJECT_QUIT_TO_PROJECT_MANAGER, true),
	};
	add_rows(project_menu, leaving, icons);
}

void EditorNode::_build_settings_menu(bool in_dark_mode) {
	if (!settings_menu) {
		return;
	}
	settings_menu->clear(false);
	const IconSource icons{ this, menu_type == MENU_TYPE_GLOBAL, in_dark_mode };

	static const MenuRow own_settings[] = {
		icon_row("Tools", "editor/editor_settings", EDITOR_OPEN_SETTINGS),
		separator_row(),
	};
	if (!owned_by_app_menu(menu_type == MENU_TYPE_GLOBAL)) {
		add_rows(settings_menu, own_settings, icons);
	}

	settings_menu->add_submenu_entity_item(TTRC("Editor Docks"), editor_dock_manager->get_docks_menu());
	if (!editor_layouts) {
		editor_layouts = heap_new(PopupMenu);
		editor_layouts->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorNode::_layout_menu_option));
	}
	settings_menu->add_submenu_entity_item(TTRC("Editor Layout"), editor_layouts);
	settings_menu->add_separator();

	settings_menu->add_shortcut(ED_GET_SHORTCUT("editor/take_screenshot"), EDITOR_TAKE_SCREENSHOT);
	settings_menu->set_item_tooltip(-1, TTRC("Screenshots are stored in the user data folder (\"user://\")."));

	settings_menu->add_shortcut(ED_GET_SHORTCUT("editor/fullscreen_mode"), EDITOR_TOGGLE_FULLSCREEN);
	settings_menu->add_separator();

#ifndef ANDROID_ENABLED
	const bool one_folder = EditorPaths::get_singleton()->get_data_dir() == EditorPaths::get_singleton()->get_config_dir();
	if (one_folder) {
		settings_menu->add_item(TTRC("Open Editor Data/Settings Folder"), EDITOR_OPEN_DATA_FOLDER);
	} else {
		settings_menu->add_item(TTRC("Open Editor Data Folder"), EDITOR_OPEN_DATA_FOLDER);
		settings_menu->add_item(TTRC("Open Editor Settings Folder"), EDITOR_OPEN_CONFIG_FOLDER);
	}
	settings_menu->add_separator();
#endif

	static const MenuRow management[] = {
		item_row(TTRC("Manage Editor Features..."), EDITOR_MANAGE_FEATURE_PROFILES),
		item_row(TTRC("Manage Export Templates..."), EDITOR_MANAGE_EXPORT_TEMPLATES),
#if !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
		item_row(TTRC("Configure FBX Importer..."), EDITOR_CONFIGURE_FBX_IMPORTER),
#endif
	};
	add_rows(settings_menu, management, icons);
}

void EditorNode::_build_help_menu(bool in_dark_mode) {
	if (!help_menu) {
		return;
	}
	help_menu->clear(false);
	const bool global_menu = menu_type == MENU_TYPE_GLOBAL;
	const IconSource icons{ this, global_menu, in_dark_mode };

	const bool uses_system_help = global_menu && NativeMenu::get_singleton()->has_system_menu(NativeMenu::HELP_MENU_ID);
	help_menu->set_system_menu(uses_system_help ? NativeMenu::HELP_MENU_ID : NativeMenu::INVALID_MENU_ID);

	static const MenuRow searching[] = {
		icon_row("HelpSearch", "editor/editor_help", HELP_SEARCH),
		separator_row(),
		shortcut_row("editor/online_docs", HELP_DOCS),
		shortcut_row("editor/community", HELP_COMMUNITY),
		separator_row(),
		icon_row("ActionCopy", "editor/copy_system_info", HELP_COPY_SYSTEM_INFO),
	};
	add_rows(help_menu, searching, icons);
	help_menu->set_item_tooltip(-1, TTRC("Copies the system info as a single-line text into the clipboard."));

	static const MenuRow reporting[] = {
		shortcut_row("editor/report_a_bug", HELP_REPORT_A_BUG),
		separator_row(),
	};
	add_rows(help_menu, reporting, icons);

	static const MenuRow about_rows[] = { icon_row("Orblit", "editor/about", HELP_ABOUT) };
	if (!owned_by_app_menu(global_menu)) {
		add_rows(help_menu, about_rows, icons);
	}
}

EditorNode::MenuType EditorNode::_wanted_menu_type() const {
	const bool embedded_menu = GET_EDITOR_SETTING("interface/editor/appearance/use_embedded_menu");
	if (!embedded_menu && NativeMenu::get_singleton()->has_feature(NativeMenu::FEATURE_GLOBAL_MENU)) {
		return MENU_TYPE_GLOBAL;
	}
	const bool collapsed = GET_EDITOR_SETTING("interface/editor/appearance/collapse_main_menu");
	return collapsed ? MENU_TYPE_COMPACT : MENU_TYPE_FULL;
}

void EditorNode::_destroy_main_menu() {
	// The menus are reused, so they leave their parent before it is freed.
	const auto release_menus_from = [this](Entity *in_parent) {
		for (PopupMenu *menu : main_menu_items) {
			if (menu->get_parent() == in_parent) {
				in_parent->remove_child(menu);
			}
		}
	};

	if (main_menu_bar) {
		release_menus_from(main_menu_bar);
		heap_delete(main_menu_bar);
		main_menu_bar = nullptr;
	}
	if (main_menu_button) {
		PopupMenu *popup = main_menu_button->get_popup();
		popup->clear(false);
		release_menus_from(popup);
		heap_delete(main_menu_button);
		main_menu_button = nullptr;
	}
	heap_delete(menu_btn_spacer);
	menu_btn_spacer = nullptr;
}

void EditorNode::_create_compact_main_menu() {
	main_menu_button = heap_new(MenuButton);
	main_menu_button->set_text(TTRC("Main Menu"));
	main_menu_button->set_theme_type_variation("MainScreenButton");
	main_menu_button->set_focus_mode(Control::FOCUS_NONE);
	if (is_inside_stage()) {
		main_menu_button->set_button_icon(theme->get_icon(CACHED_NAME("TripleBar"), EditorStringName(EditorIcons)));
	}
	main_menu_button->set_switch_on_hover(true);

	for (PopupMenu *menu : main_menu_items) {
		if (menu != apple_menu) {
			main_menu_button->get_popup()->add_submenu_entity_item(menu->get_name(), menu);
		}
	}

#ifdef ANDROID_ENABLED
	// The spacer lines the menu icon up with the buttons of the touch actions panel.
	menu_btn_spacer = heap_new(Control);
	menu_btn_spacer->set_custom_minimum_size(Vector2(8, 0) * EDSCALE);
	header_left->add_child(menu_btn_spacer);
	header_left->move_child(menu_btn_spacer, left_menu_spacer->get_index() + 1);
#endif
	header_left->add_child(main_menu_button);
	Control *anchor = menu_btn_spacer ? static_cast<Control *>(menu_btn_spacer) : static_cast<Control *>(left_menu_spacer);
	header_left->move_child(main_menu_button, anchor->get_index() + 1);
}

void EditorNode::_create_main_menu_bar() {
	const bool is_global = menu_type == MENU_TYPE_GLOBAL;
	main_menu_bar = heap_new(MenuBar);
	main_menu_bar->set_theme_type_variation("MainMenuBar");
	main_menu_bar->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	main_menu_bar->set_mouse_filter(Control::MOUSE_FILTER_STOP);
	main_menu_bar->set_switch_on_hover(true);
	main_menu_bar->set_prefer_global_menu(is_global);
	main_menu_bar->set_start_index(0); // The main menu goes first in the global menu.

	// The app menu belongs to the system menu bar only.
	for (PopupMenu *menu : main_menu_items) {
		if (is_global || menu != apple_menu) {
			main_menu_bar->add_child(menu);
		}
	}
	header_left->add_child(main_menu_bar);
	header_left->move_child(main_menu_bar, left_menu_spacer->get_index() + 1);
}

void EditorNode::_update_main_menu_type() {
	const MenuType wanted = _wanted_menu_type();
	if (wanted == menu_type) {
		return;
	}
	menu_type = wanted;
	// The row is shorter when the system menu bar holds the menus.
	member_callable(this, &EditorNode::_titlebar_resized).call_deferred();

	const bool dark_mode = DisplaySystem::get_singleton()->is_dark_mode_supported() && DisplaySystem::get_singleton()->is_dark_mode();
	_build_file_menu(dark_mode);
	_build_edit_menu(dark_mode);
	_build_project_menu(dark_mode);
	_build_settings_menu(dark_mode);
	_build_help_menu(dark_mode);

	_destroy_main_menu();
	if (wanted == MENU_TYPE_COMPACT) {
		_create_compact_main_menu();
	} else {
		_create_main_menu_bar();
	}
}

/**************************************************************************/
/*  editor_node_builder_menus.cpp                                         */

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_data.h"
#include "editor/editor_main_screen.h"
#include "editor/editor_node.h"
#include "editor/editor_node_builder.h"
#include "editor/export/export_template_manager.h"
#include "editor/export/project_export.h"
#include "editor/file_system/dependency_editor.h"
#include "editor/import/audio_stream_import_settings.h"
#include "editor/import/dynamic_font_import_settings.h"
#include "editor/import/fbx_importer_manager.h"
#include "editor/import/spatial/scene_import_settings.h"
#include "editor/run/editor_run_bar.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/settings/editor_build_profile.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_feature_profile.h"
#include "editor/settings/editor_layouts_dialog.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/editor_settings_dialog.h"
#include "editor/settings/project_settings_editor.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_panel_menu.h"
#include "editor/widgets/editor_scene_tabs.h"
#include "editor/widgets/editor_search_chip.h"
#include "editor/widgets/editor_switcher.h"
#include "editor/widgets/editor_title_bar.h" // IWYU pragma: keep. `make_spacer` takes it as an `Entity`.
#include "editor/widgets/progress_dialog.h"
#include "scene/ui/control.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/panel_container.h"
#include "systems/display/display_system.h"

#ifndef ANDROID_ENABLED
#include "editor/export/android_sdk_manager.h"
#endif

namespace {
struct ShortcutRow {
	const char *path;
	const char *label;
	Key key = Key::NONE;
	Key mac_key = Key::NONE; // Replaces the key on macOS when set.
	const char *command = nullptr; // Name in the command palette when it differs from the label.
	bool in_palette = true;
};

void register_rows(const ShortcutRow *in_rows, size_t in_count) {
	for (size_t i = 0; i < in_count; i++) {
		const ShortcutRow &row = in_rows[i];
		if (row.in_palette) {
			ED_SHORTCUT_AND_COMMAND(row.path, row.label, row.key, row.command ? String(row.command) : String());
		} else {
			ED_SHORTCUT(row.path, row.label, row.key);
		}
		if (row.mac_key != Key::NONE) {
			ED_SHORTCUT_OVERRIDE(row.path, "macos", row.mac_key);
		}
	}
}

const ShortcutRow SCENE_ROWS[] = {
	{ "editor/next_tab", TTRC("Next Scene Tab"), KeyModifierMask::CTRL + Key::TAB, Key::NONE, nullptr, false },
	{ "editor/prev_tab", TTRC("Previous Scene Tab"), KeyModifierMask::CTRL + KeyModifierMask::SHIFT + Key::TAB, Key::NONE, nullptr, false },
	{ "editor/filter_files", TTRC("Focus FileSystem Filter"), KeyModifierMask::CMD_OR_CTRL + KeyModifierMask::ALT + Key::P, Key::NONE, nullptr, false },
	{ "editor/new_scene", TTRC("New Scene"), KeyModifierMask::CMD_OR_CTRL + Key::N },
	{ "editor/new_inherited_scene", TTRC("New Inherited Scene..."), KeyModifierMask::CMD_OR_CTRL + KeyModifierMask::SHIFT + Key::N },
	{ "editor/open_scene", TTRC("Open Scene..."), KeyModifierMask::CMD_OR_CTRL + Key::O },
	{ "editor/reopen_closed_scene", TTRC("Reopen Closed Scene"), KeyModifierMask::CMD_OR_CTRL + KeyModifierMask::SHIFT + Key::T },
	{ "editor/save_scene", TTRC("Save Scene"), KeyModifierMask::CMD_OR_CTRL + Key::S },
	{ "editor/save_scene_as", TTRC("Save Scene As..."), KeyModifierMask::CMD_OR_CTRL + KeyModifierMask::SHIFT + Key::S },
	{ "editor/save_all_scenes", TTRC("Save All Scenes"), KeyModifierMask::CMD_OR_CTRL + KeyModifierMask::SHIFT + KeyModifierMask::ALT + Key::S },
};

const ShortcutRow PROJECT_ROWS[] = {
	{ "editor/quick_open_scene", TTRC("Quick Open Scene..."), KeyModifierMask::CMD_OR_CTRL + KeyModifierMask::SHIFT + Key::O },
	{ "editor/quick_open_script", TTRC("Quick Open Script..."), KeyModifierMask::CMD_OR_CTRL + KeyModifierMask::ALT + Key::O },
	{ "editor/export_as_mesh_library", TTRC("MeshLibrary..."), Key::NONE, Key::NONE, nullptr, false },
	{ "editor/reload_saved_scene", TTRC("Reload Saved Scene") },
	{ "editor/close_scene", TTRC("Close Scene"), KeyModifierMask::CMD_OR_CTRL + KeyModifierMask::SHIFT + Key::W, KeyModifierMask::CMD_OR_CTRL + Key::W },
	{ "editor/close_all_scenes", TTRC("Close All Scenes") },
	{ "editor/editor_settings", TTRC("Editor Settings..."), KeyModifierMask::CMD_OR_CTRL + Key::COMMA },
	{ "editor/file_quit", TTRC("Quit"), KeyModifierMask::CMD_OR_CTRL + Key::Q },
	{ "editor/project_settings", TTRC("Project Settings..."), KeyModifierMask::CMD_OR_CTRL + KeyModifierMask::SHIFT + Key::COMMA, Key::NONE, TTRC("Project Settings") },
	{ "editor/find_in_files", TTRC("Find in Files..."), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::F },
	{ "editor/replace_in_files", TTRC("Replace in Files..."), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::R },
	{ "editor/export", TTRC("Export..."), Key::NONE, Key::NONE, TTRC("Export") },
	{ "editor/orphan_resource_explorer", TTRC("Orphan Resource Explorer...") },
	{ "editor/engine_compilation_configuration_editor", TTRC("Engine Compilation Configuration Editor...") },
	{ "editor/upgrade_project", TTRC("Upgrade Project Files...") },
	{ "editor/clear_project_cache", TTRC("Clear Project Cache...") },
#ifdef WEB_ENABLED
	{ "editor/download_project_source", TTRC("Download Project") },
#endif
	{ "editor/reload_current_project", TTRC("Reload Current Project") },
	{ "editor/quit_to_project_list", TTRC("Quit to Project List"), KeyModifierMask::CTRL + KeyModifierMask::SHIFT + Key::Q, KeyModifierMask::META + KeyModifierMask::CTRL + KeyModifierMask::ALT + Key::Q },
	{ "editor/command_palette", TTRC("Command Palette..."), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::P, Key::NONE, nullptr, false },
	{ "editor/take_screenshot", TTRC("Take Screenshot"), KeyModifierMask::CTRL | Key::F12, KeyModifierMask::META | Key::F12 },
	{ "editor/fullscreen_mode", TTRC("Toggle Fullscreen"), KeyModifierMask::SHIFT | Key::F11, KeyModifierMask::META | KeyModifierMask::CTRL | Key::F },
	{ "editor/editor_help", TTRC("Search Help..."), Key::F1, KeyModifierMask::ALT | Key::SPACE },
	{ "editor/online_docs", TTRC("Online Documentation") },
	{ "editor/community", TTRC("Community") },
	{ "editor/copy_system_info", TTRC("Copy System Info") },
	{ "editor/report_a_bug", TTRC("Report a Bug") },
	{ "editor/about", TTRC("About Orblit...") },
};

// Ctrl+F1 and up, because F2 renames nodes in the scene tree dock.
const ShortcutRow WORKSPACE_ROWS[] = {
	{ "editor/editor_2d", TTRC("Open 2D Workspace"), KeyModifierMask::CTRL | Key::F1, KeyModifierMask::META | KeyModifierMask::CTRL | Key::KEY_1 },
	{ "editor/editor_3d", TTRC("Open 3D Workspace"), KeyModifierMask::CTRL | Key::F2, KeyModifierMask::META | KeyModifierMask::CTRL | Key::KEY_2 },
	{ "editor/editor_script", TTRC("Open Script Editor"), KeyModifierMask::CTRL | Key::F3, KeyModifierMask::META | KeyModifierMask::CTRL | Key::KEY_3 },
	{ "editor/editor_game", TTRC("Open Game View"), KeyModifierMask::CTRL | Key::F4, KeyModifierMask::META | KeyModifierMask::CTRL | Key::KEY_4 },
	// The 3D editor takes Ctrl+1 to Ctrl+3 for its viewport layouts, so the places add Alt. macOS keeps plain Ctrl.
	{ "editor/place_world", TTRC("Open World"), KeyModifierMask::CTRL | KeyModifierMask::ALT | Key::KEY_1, KeyModifierMask::CTRL | Key::KEY_1 },
	{ "editor/place_logic", TTRC("Open Logic"), KeyModifierMask::CTRL | KeyModifierMask::ALT | Key::KEY_2, KeyModifierMask::CTRL | Key::KEY_2 },
	{ "editor/place_game", TTRC("Open Game"), KeyModifierMask::CTRL | KeyModifierMask::ALT | Key::KEY_3, KeyModifierMask::CTRL | Key::KEY_3 },
	{ "editor/editor_next", TTRC("Open the next Editor") },
	{ "editor/editor_prev", TTRC("Open the previous Editor") },
};

template <size_t N>
void register_rows(const ShortcutRow (&in_rows)[N]) {
	register_rows(in_rows, N);
}

Control *make_spacer(Entity *in_parent) {
	Control *spacer = make_child(in_parent, heap_new(Control));
	spacer->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	return spacer;
}

// A floating card on the header. Its padding still drags the window.
PanelContainer *make_header_card(Entity *in_parent, Control *in_content) {
	PanelContainer *card = make_child(in_parent, heap_new(PanelContainer));
	card->set_theme_type_variation("HeaderCard");
	card->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	card->add_child(in_content);
	return card;
}
} // namespace

void EditorNodeBuilder::create_tool_dialogs() {
	Entity *base = node.gui_base;

	node.save_accept = heap_new(AcceptDialog);
	node.save_accept->set_unparent_when_invisible(true);
	node.save_accept->connect(SCENE_NAME(confirmed), member_callable(&node, &EditorNode::_menu_option).bind(int(EditorNode::SCENE_SAVE_AS_SCENE)));

	node.project_export = make_child(base, heap_new(ProjectExportDialog));
	node.dependency_error = make_child(base, heap_new(DependencyErrorDialog));
	node.editor_settings_dialog = make_child(base, heap_new(EditorSettingsDialog));
	node.editor_settings_dialog->connect("restart_requested", member_callable(&node, &EditorNode::restart_editor).bind(false));
	node.project_settings_editor = make_child(base, heap_new(ProjectSettingsEditor(&node.editor_data)));
	node.scene_import_settings = make_child(base, heap_new(SceneImportSettingsDialog));
	node.audio_stream_import_settings = make_child(base, heap_new(AudioStreamImportSettingsDialog));
	node.fontdata_import_settings = make_child(base, heap_new(DynamicFontImportSettingsDialog));
	node.export_template_manager = make_child(base, heap_new(ExportTemplateManager));
	node.feature_profile_manager = make_child(base, heap_new(EditorFeatureProfileManager));
	node.build_profile_manager = make_child(base, heap_new(EditorBuildProfileManager));
	node.feature_profile_manager->connect("current_feature_profile_changed", member_callable(&node, &EditorNode::_feature_profile_changed));

#if !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
	node.fbx_importer_manager = make_child(base, heap_new(FBXImporterManager));
#endif
#ifndef ANDROID_ENABLED
	node.android_sdk_manager = make_child(base, heap_new(AndroidSDKManager));
#endif

	node.warning = heap_new(AcceptDialog);
	node.warning->set_unparent_when_invisible(true);
	node.warning->add_button(TTRC("Copy Text"), true, "copy");
	node.warning->connect("custom_action", member_callable(&node, &EditorNode::_copy_warning));

	node.clear_cache_dialog = make_child(base, heap_new(ConfirmationDialog));
	node.clear_cache_dialog->set_autowrap(true);
	node.clear_cache_dialog->set_text(TTRC("Clear all caches for the current project, including the cache for imported assets, exported assets, shaders, UIDs, scripts, and scene groups. New caches will be built upon restarting or exporting the project.\n\nNote that clearing the cache is almost always a workaround for a bug. If you can consistently reproduce the invalid cache or unexpected behavior that is solved by clearing the cache, please report this bug (\"Help > Report a Bug\") with reproduction steps."));
	node.clear_cache_dialog->set_ok_button_text(TTRC("Clear & Restart"));
	node.clear_cache_dialog->get_label()->set_custom_minimum_size(Vector2(600 * EDSCALE, 0));
	node.clear_cache_dialog->connect(SCENE_NAME(confirmed), member_callable(&node, &EditorNode::_clear_cache_confirmed));
}

void EditorNodeBuilder::register_menu_shortcuts() {
	node.command_palette = EditorCommandPalette::get_singleton();
	node.command_palette->set_title(TTR("Command Palette"));
	node.gui_base->add_child(node.command_palette);

	register_rows(SCENE_ROWS);
	ED_SHORTCUT_ARRAY_AND_COMMAND("editor/quick_open", TTRC("Quick Open..."), { int32_t(KeyModifierMask::SHIFT + KeyModifierMask::ALT + Key::O), int32_t(KeyModifierMask::CMD_OR_CTRL + Key::P) });
	ED_SHORTCUT_OVERRIDE_ARRAY("editor/quick_open", "macos", { int32_t(KeyModifierMask::META + KeyModifierMask::CTRL + Key::O), int32_t(KeyModifierMask::CMD_OR_CTRL + Key::P) });
	register_rows(PROJECT_ROWS);
	register_rows(WORKSPACE_ROWS);
}

void EditorNodeBuilder::create_menu_bar() {
	DisplaySystem *display = DisplaySystem::get_singleton();
	can_expand_into_title = bool(GET_EDITOR_SETTING("interface/editor/appearance/expand_to_title")) && display->has_feature(DisplaySystemEnums::FEATURE_EXTEND_TO_TITLE);

#ifdef MACOS_ENABLED
	if (NativeMenu::get_singleton()->has_system_menu(NativeMenu::APPLICATION_MENU_ID)) {
		PopupMenu *apple = heap_new(PopupMenu);
		node.apple_menu = apple;
		apple->set_system_menu(NativeMenu::APPLICATION_MENU_ID);
		node._add_to_main_menu("Apple", apple);

		const bool dark = display->is_dark_mode_supported() && display->is_dark_mode();
		apple->add_icon_shortcut(node.get_editor_theme_native_menu_icon(CACHED_NAME("Tools"), node.menu_type == EditorNode::MENU_TYPE_GLOBAL, dark), ED_GET_SHORTCUT("editor/editor_settings"), EditorNode::EDITOR_OPEN_SETTINGS);
		apple->add_separator();
		apple->connect(SCENE_NAME(id_pressed), member_callable(&node, &EditorNode::_menu_option));
	}
#endif

	node.header_left = heap_new(HBoxContainer);
	make_header_card(node.title_bar, node.header_left);
	// Keeps the menus clear of the window buttons on the left.
	node.left_menu_spacer = make_spacer(node.header_left);

	const auto open_menu = [this](const char *in_title, bool in_routes_ids, const Callable &in_before_popup = Callable()) {
		PopupMenu *menu = heap_new(PopupMenu);
		if (in_routes_ids) {
			menu->connect(SCENE_NAME(id_pressed), member_callable(&node, &EditorNode::_menu_option));
		}
		if (in_before_popup.is_valid()) {
			menu->connect("about_to_popup", in_before_popup);
		}
		node._add_to_main_menu(in_title, menu);
		return menu;
	};
	node.file_menu = open_menu(TTRC("File"), true, member_callable(&node, &EditorNode::_update_file_menu_opened));
	node.edit_menu = open_menu(TTRC("Edit"), true, member_callable(&node, &EditorNode::_update_undo_redo_allowed));
	node.project_menu = open_menu(TTRC("Project"), true);
	// The debugger plugin adds and handles the options of this menu, so it routes no ids here.
	node.debug_menu = open_menu(TTRC("Debug"), false);
	node.settings_menu = open_menu(TTRC("Settings"), true);
	node.help_menu = open_menu(TTRC("Help"), true);
	node._update_main_menu_type();
	create_project_button();
	create_title_bar_controls();
}

void EditorNodeBuilder::create_project_button() {
	MenuButton *button = make_child(node.header_left, heap_new(MenuButton));
	node.project_button = button;
	button->set_flat(false);
	button->set_theme_type_variation("HeaderPanelButton");
	button->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	button->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	// The main menu already answers these shortcuts.
	button->set_disable_shortcuts(true);

	PopupMenu *popup = button->get_popup();
	popup->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_ALWAYS);
	popup->add_shortcut(ED_GET_SHORTCUT("editor/project_settings"), EditorNode::PROJECT_OPEN_SETTINGS);
	popup->add_shortcut(ED_GET_SHORTCUT("editor/export"), EditorNode::PROJECT_EXPORT);
	popup->add_separator();
	popup->add_shortcut(ED_GET_SHORTCUT("editor/quit_to_project_list"), EditorNode::PROJECT_QUIT_TO_PROJECT_MANAGER);
	popup->connect(SCENE_NAME(id_pressed), member_callable(&node, &EditorNode::_menu_option));
}

// The scene tabs follow the project button, and Play sits in the middle of the window.
void EditorNodeBuilder::create_title_bar_controls() {
	node.scene_tabs->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	node.scene_tabs->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	node.header_left->add_child(node.scene_tabs);

	// The title bar stretches the control before Play. This keeps the left card as wide as its content.
	make_spacer(node.title_bar)->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	node.project_run_bar = heap_new(EditorRunBar);
	node.project_run_bar->set_mouse_filter(Control::MOUSE_FILTER_STOP);
	node.project_run_bar->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	node.title_bar->set_center_control(make_header_card(node.title_bar, node.project_run_bar));
	node.project_run_bar->connect("play_pressed", member_callable(&node, &EditorNode::_project_run_started));
	node.project_run_bar->connect("stop_pressed", member_callable(&node, &EditorNode::_project_run_stopped));
}

void EditorNodeBuilder::create_renderer_selector() {
	OptionButton *selector = heap_new(OptionButton);
	node.renderer = selector;
	selector->set_flat(true);
	selector->set_theme_type_variation("TopBarOptionButton");
	selector->set_fit_to_longest_item(false);
	selector->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	selector->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	selector->set_tooltip_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_ALWAYS);
	selector->set_tooltip_text(TTRC("Choose a renderer.\n\nNotes:\n- On mobile platforms, the Mobile renderer is used if Forward+ is selected here.\n- On the web platform, the Compatibility renderer is always used."));
	selector->set_accessibility_name(TTRC("Renderer"));
	node.right_menu_hb->add_child(selector);
}

void EditorNodeBuilder::fill_renderer_selector() {
	OptionButton *selector = node.renderer;
	const String project_method = String(GET_PROJECT_SETTING("rendering/renderer/rendering_method")).to_lower();
	const String running_method = OS::get_singleton()->get_current_rendering_method().to_lower();

	if (project_method != running_method) {
		// The command line overrides the method of the project, so only that one is offered.
		selector->add_item(String()); // The text is set on a translation change.
		selector->set_item_metadata(-1, running_method);
		return;
	}

	selector->connect(SCENE_NAME(item_selected), member_callable(&node, &EditorNode::_renderer_selected));
	// Methods are compared as strings, so everything is lower case. The UI shows "Vulkan" with a capital.
	const PackedStringArray methods = ProjectSettings::get_singleton()->get_custom_property_info().get(StringName("rendering/renderer/rendering_method")).hint_string.split(",", false);
	for (int i = 0; i < methods.size(); i++) {
		const String method = methods[i].to_lower();
		if (method == "dummy") {
			continue;
		}
		selector->add_item(String());
		selector->set_item_metadata(-1, method);
		if (method == project_method) {
			selector->select(i);
		}
	}
}

void EditorNodeBuilder::create_header_controls() {
	// Pushes the right card to the edge.
	make_spacer(node.title_bar)->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	node.right_menu_hb = heap_new(HBoxContainer);
	make_header_card(node.title_bar, node.right_menu_hb);
	node.right_menu_hb->set_mouse_filter(Control::MOUSE_FILTER_STOP);
	node.right_menu_hb->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	node.right_menu_hb->add_theme_constant_override("separation", EDSCALE_RND(8));

	create_renderer_selector();
	// Keeps the right card clear of the window buttons on the right.
	node.right_menu_spacer = make_spacer(node.title_bar);
	node.right_menu_spacer->hide();

	fill_renderer_selector();
	node._update_renderer_color();
	node.renderer->set_visible(GET_EDITOR_SETTING("interface/editor/appearance/show_renderer_selector"));

	node.progress_hb = heap_new(BackgroundProgress);
	node.layout_dialog = make_child(node.gui_base, heap_new(EditorLayoutsDialog));
	node.layout_dialog->set_hide_on_ok(false);
	node.layout_dialog->set_size(Size2(225, 270) * EDSCALE);
	node.layout_dialog->connect("name_confirmed", member_callable(&node, &EditorNode::_dialog_action));
}

void EditorNodeBuilder::create_header_widgets() {
	// The tab strip stays in the tree because the dock code drives it. The switcher shows the same screens.
	node.editor_main_screen->get_internal_container()->hide();
	node.main_screen_switcher = make_child(node.right_menu_hb, heap_new(EditorSwitcher(node.editor_main_screen)));

	EditorSearchChip *search_chip = make_child(node.right_menu_hb, heap_new(EditorSearchChip(ED_GET_SHORTCUT("editor/command_palette"))));
	search_chip->connect(SCENE_NAME(pressed), member_callable(&node, &EditorNode::_open_command_palette));

	// The side panels are built with the docks below, and each joins this menu.
	panel_menu = make_child(node.right_menu_hb, heap_new(EditorPanelMenu));
	panel_menu->set_custom_minimum_size(Size2(EDSCALE_RND(PANEL_BUTTON_SIZE), EDSCALE_RND(PANEL_BUTTON_SIZE)));
}

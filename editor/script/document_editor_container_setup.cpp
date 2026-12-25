/**************************************************************************/
/*  document_editor_container_setup.cpp                                   */

#include "core/object/callable_mp.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_paths.h"
#include "editor/scene/editor_scene_tabs.h"
#include "editor/script/code_file_dialog.h"
#include "editor/script/script_create_dialog.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/script/syntax_highlighters.h"
#include "editor/script/text_editor.h"
#include "editor/settings/editor_settings.h"
#include "editor/shader/shader_create_dialog.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/code_editor.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/stage/stage.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/separator.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/tree.h"
#include "systems/display/display_system.h"

namespace {

Button *new_flat_header_button() {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	return button;
}

MenuButton *new_header_menu(Control *in_owner, const String &in_title) {
	MenuButton *menu = heap_new(MenuButton);
	menu->set_theme_type_variation("FlatMenuButton");
	menu->set_flat(false);
	menu->set_text(in_title);
	menu->set_switch_on_hover(true);
	menu->set_shortcut_context(in_owner);
	return menu;
}

Button *new_history_button(Control *in_owner, const String &in_tooltip, const char *in_shortcut_id) {
	Button *button = new_flat_header_button();
	button->set_tooltip_text(in_tooltip);
	button->set_shortcut(ED_GET_SHORTCUT(in_shortcut_id));
	button->set_shortcut_context(in_owner);
	button->set_disabled(true);
	return button;
}

template <typename Highlighter>
Ref<EditorSyntaxHighlighter> new_highlighter() {
	Ref<Highlighter> highlighter;
	highlighter.instantiate();
	return highlighter;
}

struct ShortcutRow {
	const char *path;
	const char *label;
	Key keycode;
	Key second_keycode;
};

} // namespace

void DocumentEditorContainer::_build_layout() {
	VBoxContainer *root_column = heap_new(VBoxContainer);
	add_child(root_column);

	menu_hb = heap_new(HBoxContainer);
	root_column->add_child(menu_hb);

	script_split = heap_new(HSplitContainer);
	script_split->set_v_size_flags(SIZE_EXPAND_FILL);
	script_split->set_drag_nested_intersections(true);
	root_column->add_child(script_split);

#ifdef ANDROID_ENABLED
	virtual_keyboard_spacer = heap_new(Control);
	virtual_keyboard_spacer->set_h_size_flags(SIZE_EXPAND_FILL);
	root_column->add_child(virtual_keyboard_spacer);
#endif

	list_split = heap_new(VSplitContainer);
	list_split->set_v_size_flags(SIZE_EXPAND_FILL);
	list_split->set_drag_nested_intersections(true);
	script_split->add_child(list_split);

	document_list = heap_new(DocumentList(this));
	list_split->add_child(document_list);
	script_split->set_split_offset(200 * EDSCALE);

	document_outline = heap_new(DocumentOutline(this));
	document_outline->set_v_size_flags(SIZE_EXPAND_FILL);
	document_outline->set_custom_minimum_size(Size2(0, 90));
	list_split->add_child(document_outline);

	VBoxContainer *editor_column = heap_new(VBoxContainer);
	script_split->add_child(editor_column);

	tab_container = heap_new(TabContainer);
	tab_container->set_tabs_visible(false);
	tab_container->set_custom_minimum_size(Size2(200, 0) * EDSCALE);
	editor_column->add_child(tab_container);
	tab_container->set_h_size_flags(SIZE_EXPAND_FILL);
	tab_container->set_v_size_flags(SIZE_EXPAND_FILL);

	// Only the Logic screen has modes. The shader panel keeps its tabs as they are.
	if (is_main_editor) {
		mode_area = _make_mode_area();
		editor_column->add_child(mode_area);
	}

	find_replace_bar = heap_new(FindReplaceBar);
	editor_column->add_child(find_replace_bar);
	find_replace_bar->hide();
}

void DocumentEditorContainer::_register_shortcuts() {
	constexpr Key NO_KEY = Key::NONE;
	constexpr KeyModifierMask CMD = KeyModifierMask::CMD_OR_CTRL;
	// Key::GREATER and Key::LESS do not work as shortcuts, so the period and comma stand in for them.
	static const ShortcutRow rows[] = {
		{ "script_editor/sort_documents", TTRC("Sort Documents"), NO_KEY, NO_KEY },
		{ "script_editor/move_document_up", TTRC("Move Document Up"), NO_KEY, NO_KEY },
		{ "script_editor/move_document_down", TTRC("Move Document Down"), NO_KEY, NO_KEY },
		{ "script_editor/next_script", TTRC("Next Script"), CMD | KeyModifierMask::SHIFT | Key::PERIOD, NO_KEY },
		{ "script_editor/prev_script", TTRC("Previous Script"), CMD | KeyModifierMask::SHIFT | Key::COMMA, NO_KEY },
		{ "script_editor/save", TTRC("Save"), KeyModifierMask::ALT | CMD | Key::S, NO_KEY },
		{ "script_editor/save_as", TTRC("Save As..."), NO_KEY, NO_KEY },
		{ "script_editor/save_all", TTRC("Save All"), KeyModifierMask::SHIFT | KeyModifierMask::ALT | Key::S, NO_KEY },
		{ "script_editor/reload_script_soft", TTRC("Soft Reload Tool Script"), CMD | KeyModifierMask::ALT | Key::R, NO_KEY },
		{ "script_editor/run_file", TTRC("Run"), CMD | KeyModifierMask::SHIFT | Key::X, NO_KEY },
		{ "script_editor/copy_path", TTRC("Copy File Path"), NO_KEY, NO_KEY },
		{ "script_editor/copy_uid", TTRC("Copy File UID"), NO_KEY, NO_KEY },
		{ "script_editor/show_in_file_system", TTRC("Show in FileSystem"), NO_KEY, NO_KEY },
		{ "script_editor/history_previous", TTRC("History Previous"), KeyModifierMask::ALT | Key::LEFT, Key::BACK },
		{ "script_editor/history_next", TTRC("History Next"), KeyModifierMask::ALT | Key::RIGHT, Key::FORWARD },
		{ "script_editor/close_file", TTRC("Close"), CMD | Key::W, NO_KEY },
		{ "script_editor/close_all", TTRC("Close All"), NO_KEY, NO_KEY },
		{ "script_editor/close_other_tabs", TTRC("Close Other Tabs"), NO_KEY, NO_KEY },
		{ "script_editor/close_tabs_below", TTRC("Close Tabs Below"), NO_KEY, NO_KEY },
		{ "script_editor/close_docs", TTRC("Close Docs"), NO_KEY, NO_KEY },
		{ "script_editor/toggle_files_panel", TTRC("Toggle Files Panel"), CMD | Key::BACKSLASH, NO_KEY },
		{ "script_editor/zen_mode", TTRC("Zen Mode"), KeyModifierMask::ALT | KeyModifierMask::SHIFT | Key::Z, NO_KEY },
	};
	for (const ShortcutRow &row : rows) {
		if (row.second_keycode == NO_KEY) {
			ED_SHORTCUT(row.path, row.label, row.keycode);
		} else {
			ED_SHORTCUT_ARRAY(row.path, row.label, { int32_t(row.keycode), int32_t(row.second_keycode) });
		}
	}

	ED_SHORTCUT_OVERRIDE("script_editor/save_all", "macos", KeyModifierMask::META | KeyModifierMask::CTRL | Key::S);
	ED_SHORTCUT_OVERRIDE("script_editor/history_previous", "macos", KeyModifierMask::ALT | KeyModifierMask::META | Key::LEFT);
	ED_SHORTCUT_OVERRIDE("script_editor/history_next", "macos", KeyModifierMask::ALT | KeyModifierMask::META | Key::RIGHT);
}

void DocumentEditorContainer::_build_file_menu() {
	file_menu = new_header_menu(this, TTRC("File"));
	PopupMenu *popup = file_menu->get_popup();
	popup->connect(SCENE_NAME(id_pressed), member_callable(this, &DocumentEditorContainer::_menu_option));
	popup->connect("about_to_popup", member_callable(this, &DocumentEditorContainer::_prepare_file_menu));
	popup->connect("popup_hide", member_callable(this, &DocumentEditorContainer::_file_menu_closed));
	menu_hb->add_child(file_menu);

	recent_scripts = heap_new(PopupMenu);
	recent_scripts->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	recent_scripts->connect(SCENE_NAME(id_pressed), member_callable(this, &DocumentEditorContainer::_open_recent_script));
	_update_recent_scripts();

	theme_submenu = heap_new(PopupMenu);
	theme_submenu->add_shortcut(ED_SHORTCUT("script_editor/import_theme", TTRC("Import Theme...")), THEME_IMPORT);
	theme_submenu->add_shortcut(ED_SHORTCUT("script_editor/reload_theme", TTRC("Reload Theme")), THEME_RELOAD);
	// Saving writes a new theme file, so it sits apart from the two that read one.
	theme_submenu->add_separator();
	theme_submenu->add_shortcut(ED_SHORTCUT("script_editor/save_theme_as", TTRC("Save Theme As...")), THEME_SAVE_AS);
	theme_submenu->connect(SCENE_NAME(id_pressed), member_callable(this, &DocumentEditorContainer::_theme_option));

	constexpr KeyModifierMask CMD = KeyModifierMask::CMD_OR_CTRL;
	if (is_main_editor) {
		popup->add_shortcut(ED_SHORTCUT("script_editor/new_script", TTRC("New Script..."), CMD | Key::N), FILE_MENU_NEW);
		popup->add_shortcut(ED_SHORTCUT("script_editor/open", TTRC("Open...")), FILE_MENU_OPEN);
	} else {
		popup->add_shortcut(ED_SHORTCUT("script_editor/new_shader", TTRC("New Shader..."), CMD | Key::N), FILE_MENU_NEW_SHADER);
		popup->add_shortcut(ED_SHORTCUT("script_editor/new_include", TTRC("New Shader Include..."), CMD | KeyModifierMask::SHIFT | Key::N), FILE_MENU_NEW_INCLUDE);
		popup->add_shortcut(ED_SHORTCUT("script_editor/open_shader", TTRC("Load Shader File..."), CMD | Key::O), FILE_MENU_OPEN_SHADER);
		popup->add_shortcut(ED_SHORTCUT("script_editor/open_include", TTRC("Load Shader Include File..."), CMD | KeyModifierMask::SHIFT | Key::O), FILE_MENU_OPEN_INCLUDE);
	}
	popup->add_shortcut(ED_GET_SHORTCUT("script_editor/reopen_closed_script"), FILE_MENU_REOPEN_CLOSED);
	popup->add_submenu_entity_item(TTRC("Open Recent"), recent_scripts, FILE_MENU_OPEN_RECENT);
	popup->add_separator();
	popup->add_shortcut(ED_GET_SHORTCUT("script_editor/save"), FILE_MENU_SAVE);
	popup->add_shortcut(ED_GET_SHORTCUT("script_editor/save_as"), FILE_MENU_SAVE_AS);
	popup->add_shortcut(ED_GET_SHORTCUT("script_editor/save_all"), FILE_MENU_SAVE_ALL);
	popup->add_separator();
	popup->add_shortcut(ED_GET_SHORTCUT("script_editor/close_file"), FILE_MENU_CLOSE);
	popup->add_shortcut(ED_GET_SHORTCUT("script_editor/close_all"), FILE_MENU_CLOSE_ALL);
	popup->add_separator();
	if (is_main_editor) {
		popup->add_shortcut(ED_GET_SHORTCUT("script_editor/reload_script_soft"), FILE_MENU_SOFT_RELOAD_TOOL);
		popup->add_shortcut(ED_GET_SHORTCUT("script_editor/run_file"), FILE_MENU_RUN);
		popup->add_separator();
	}
	popup->add_submenu_entity_item(TTRC("Theme"), theme_submenu, FILE_MENU_THEME_SUBMENU);
}

void DocumentEditorContainer::_build_search_and_debug_menus() {
	script_search_menu = new_header_menu(this, TTRC("Search"));
	script_search_menu->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &DocumentEditorContainer::_menu_option));
	menu_hb->add_child(script_search_menu);

	if (!is_main_editor) {
		return;
	}
	// The debugger node owns this button and shows it when a game runs.
	MenuButton *debug_button = heap_new(MenuButton);
	debug_button->set_theme_type_variation("FlatMenuButton");
	debug_button->set_flat(false);
	menu_hb->add_child(debug_button);
	debug_button->hide();

	EditorDebuggerNode *debugger = EditorDebuggerNode::get_singleton();
	debugger->set_script_debug_button(debug_button);
	debugger->connect("goto_script_line", member_callable(this, &DocumentEditorContainer::_goto_script_line));
	debugger->connect("set_execution", member_callable(this, &DocumentEditorContainer::_set_execution));
	debugger->connect("clear_execution", member_callable(this, &DocumentEditorContainer::_clear_execution));
	debugger->connect("breakpoint_set_in_tree", member_callable(this, &DocumentEditorContainer::_set_breakpoint));
	debugger->connect("breakpoints_cleared_in_tree", member_callable(this, &DocumentEditorContainer::_clear_breakpoints));
}

// The name sits between two spacers that share the free width, so it stays centered.
void DocumentEditorContainer::_build_name_button() {
	script_name_button_hbox = heap_new(HBoxContainer);
	script_name_button_hbox->set_h_size_flags(SIZE_EXPAND_FILL);
	script_name_button_hbox->add_theme_constant_override("separation", 0);
	script_name_button_hbox->connect(SCENE_NAME(item_rect_changed), member_callable(this, &DocumentEditorContainer::_calculate_script_name_button_ratio));
	menu_hb->add_child(script_name_button_hbox);

	script_name_button_left_spacer = heap_new(Control);
	script_name_button_left_spacer->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	script_name_button_hbox->add_child(script_name_button_left_spacer);

	script_name_button = new_flat_header_button();
	script_name_button->set_flat(true);
	script_name_button->set_h_size_flags(SIZE_EXPAND_FILL);
	script_name_button->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	script_name_button->set_tooltip_text(TTRC("Navigate to document list."));
	script_name_button->connect(SCENE_NAME(pressed), member_callable(this, &DocumentEditorContainer::_on_script_name_pressed));
	script_name_button_hbox->add_child(script_name_button);

	script_name_button_right_spacer = heap_new(Control);
	script_name_button_right_spacer->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	script_name_button_hbox->add_child(script_name_button_right_spacer);
}

void DocumentEditorContainer::_build_search_and_history_buttons() {
	site_search = new_flat_header_button();
	site_search->set_accessibility_name(TTRC("Site Search"));
	site_search->connect(SCENE_NAME(pressed), member_callable(this, &DocumentEditorContainer::_menu_option).bind(SEARCH_WEBSITE));
	menu_hb->add_child(site_search);

	if (is_main_editor) {
		help_search = new_flat_header_button();
		help_search->set_accessibility_name(TTRC("Search Help"));
		help_search->set_tooltip_text(TTRC("Search the reference documentation."));
		help_search->connect(SCENE_NAME(pressed), member_callable(this, &DocumentEditorContainer::_menu_option).bind(SEARCH_HELP));
		menu_hb->add_child(help_search);
	}

	menu_hb->add_child(heap_new(VSeparator));

	script_back = new_history_button(this, TTRC("Go to previous edited document."), "script_editor/history_previous");
	menu_hb->add_child(script_back);
	script_back->connect(SCENE_NAME(pressed), member_callable(this, &DocumentEditorContainer::_history_back));

	script_forward = new_history_button(this, TTRC("Go to next edited document."), "script_editor/history_next");
	menu_hb->add_child(script_forward);
	script_forward->connect(SCENE_NAME(pressed), member_callable(this, &DocumentEditorContainer::_history_forward));

	whole_window_button = new_flat_header_button();
	whole_window_button->set_text(TTRC("Exit full screen"));
	whole_window_button->set_tooltip_text(TTRC("Dock this graph and bring the panels back. Esc does the same."));
	whole_window_button->hide();
	menu_hb->add_child(whole_window_button);
	whole_window_button->connect(SCENE_NAME(pressed), member_callable(this, &DocumentEditorContainer::_toggle_whole_window));
}

void DocumentEditorContainer::_build_header() {
	toggle_files_button = new_flat_header_button();
	toggle_files_button->set_v_size_flags(SIZE_EXPAND | SIZE_SHRINK_CENTER);
	toggle_files_button->set_tooltip_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	toggle_files_button->set_flat(true);
	toggle_files_button->set_toggle_mode(true);
	toggle_files_button->set_accessibility_name(TTRC("Toggle Document List"));
	toggle_files_button->set_shortcut_context(this);
	toggle_files_button->set_shortcut(ED_GET_SHORTCUT("script_editor/toggle_files_panel"));
	toggle_files_button->connect(SCENE_NAME(toggled), member_callable(this, &DocumentEditorContainer::_toggle_files_pressed));
	menu_hb->add_child(toggle_files_button);
	// The shader editor sits in a narrow card, so its file list starts hidden.
	const bool files_panel_shown = EditorSettings::get_singleton()->get_project_metadata("show_files_panel", config_section, is_main_editor);
	toggle_files_button->set_pressed_no_signal(files_panel_shown);
	_toggle_files_pressed(files_panel_shown);

	menu_hb->add_child(heap_new(VSeparator));

	_build_file_menu();
	_build_search_and_debug_menus();
	_build_name_button();
	_build_search_and_history_buttons();

	tab_container->connect("tab_changed", member_callable(this, &DocumentEditorContainer::ensure_select_current).unbind(1));
	tab_container->connect("tab_changed", member_callable(this, &DocumentEditorContainer::_follow_current_tab).unbind(1));
	tab_container->connect("tab_changed", member_callable(this, &DocumentEditorContainer::_update_whole_window).unbind(1));
	_update_mode_area();
}

void DocumentEditorContainer::_build_disk_changed_dialog() {
	disk_changed = heap_new(ConfirmationDialog);
	disk_changed->set_title(TTRC("Files have been modified outside Orblit"));

	VBoxContainer *body = heap_new(VBoxContainer);
	disk_changed->add_child(body);

	Label *newer_label = heap_new(Label);
	newer_label->set_text(TTRC("The following files are newer on disk:"));
	body->add_child(newer_label);

	disk_changed_list = heap_new(Tree);
	disk_changed_list->set_v_size_flags(SIZE_EXPAND_FILL);
	disk_changed_list->set_hide_root(true);
	disk_changed_list->set_accessibility_name(TTRC("The following files are newer on disk:"));
	disk_changed_list->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	body->add_child(disk_changed_list);

	Label *action_label = heap_new(Label);
	action_label->set_text(TTRC("What action should be taken?"));
	body->add_child(action_label);

	disk_changed->connect(SCENE_NAME(confirmed), member_callable(this, &DocumentEditorContainer::reload_scripts).bind(false));
	disk_changed->set_ok_button_text(TTRC("Reload from disk"));
	disk_changed->add_button(TTRC("Ignore external changes"), !DisplaySystem::get_singleton()->get_swap_cancel_ok(), "resave");
	disk_changed->connect("custom_action", member_callable(this, &DocumentEditorContainer::_resave_scripts));
	add_child(disk_changed);
}

void DocumentEditorContainer::_build_dialogs() {
	erase_tab_confirm = heap_new(ConfirmationDialog);
	erase_tab_confirm->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	erase_tab_confirm->set_ok_button_text(TTRC("Save"));
	erase_tab_confirm->add_button(TTRC("Discard"), DisplaySystem::get_singleton()->get_swap_cancel_ok(), "discard");
	erase_tab_confirm->connect(SCENE_NAME(confirmed), member_callable(this, &DocumentEditorContainer::_close_current_tab).bind(true));
	erase_tab_confirm->connect("custom_action", member_callable(this, &DocumentEditorContainer::_close_discard_current_tab));
	add_child(erase_tab_confirm);

	script_create_dialog = heap_new(ScriptCreateDialog);
	script_create_dialog->set_title(TTRC("Create Script"));
	add_child(script_create_dialog);
	script_create_dialog->connect("script_created", member_callable(this, &DocumentEditorContainer::_resource_created));

	file_dialog_option = -1;
	file_dialog = heap_new(EditorFileDialog);
	add_child(file_dialog);
	file_dialog->connect("file_selected", member_callable(this, &DocumentEditorContainer::_file_dialog_action));

	// Only the main Script screen has a Code mode.
	if (is_main_editor) {
		code_file_dialog = heap_new(CodeFileDialog);
		code_file_dialog->connect("files_created", member_callable(this, &DocumentEditorContainer::_code_files_created));
		add_child(code_file_dialog);
	}

	shader_create_dialog = heap_new(ShaderCreateDialog);
	shader_create_dialog->connect("shader_created", member_callable(this, &DocumentEditorContainer::_resource_created));
	shader_create_dialog->connect("shader_include_created", member_callable(this, &DocumentEditorContainer::_resource_created));
	add_child(shader_create_dialog);

	error_dialog = heap_new(AcceptDialog);
	add_child(error_dialog);

	_build_disk_changed_dialog();

	autosave_timer = heap_new(Timer);
	autosave_timer->set_one_shot(false);
	autosave_timer->connect(SCENE_NAME(stage_entered), member_callable(this, &DocumentEditorContainer::_update_autosave_timer));
	autosave_timer->connect("timeout", member_callable(this, &DocumentEditorContainer::_autosave_scripts));
	add_child(autosave_timer);
}

DocumentEditorContainer::DocumentEditorContainer(bool in_is_main_editor, const String &in_config_section, const String &in_cache_path) {
	is_main_editor = in_is_main_editor;
	config_section = in_config_section;
	cache_path = in_cache_path;

	script_editor_cache.instantiate();
	script_editor_cache->load(EditorPaths::get_singleton()->get_project_settings_dir().path_join(cache_path));

	_build_layout();
	_register_shortcuts();
	set_input_enabled(true);
	set_shortcut_input_enabled(true);
	_build_header();
	_build_dialogs();

	history_pos = -1;
	convert_indent_on_save = GET_EDITOR_SETTING("text_editor/behavior/files/convert_indent_on_save");
	trim_final_newlines_on_save = GET_EDITOR_SETTING("text_editor/behavior/files/trim_final_newlines_on_save");
	trim_trailing_whitespace_on_save = GET_EDITOR_SETTING("text_editor/behavior/files/trim_trailing_whitespace_on_save");

	register_syntax_highlighter(new_highlighter<EditorJSONSyntaxHighlighter>());
	register_syntax_highlighter(new_highlighter<EditorMarkdownSyntaxHighlighter>());
	register_syntax_highlighter(new_highlighter<EditorConfigFileSyntaxHighlighter>());
	register_syntax_highlighter(new_highlighter<EditorCppSyntaxHighlighter>());
	register_syntax_highlighter(new_highlighter<GDShaderSyntaxHighlighter>());
}

void DocumentEditorContainer::_apply_theme_look() {
	tab_container->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(CACHED_NAME("ScriptEditor"), EditorStringName(EditorStyles)));
	_calculate_script_name_button_size();

	if (is_main_editor) {
		help_search->set_button_icon(get_editor_theme_icon(CACHED_NAME("HelpSearch")));
	}
	site_search->set_button_icon(get_editor_theme_icon(CACHED_NAME("ExternalLink")));

	// The arrows swap in a right-to-left layout.
	const bool flipped = is_layout_rtl();
	script_forward->set_button_icon(get_editor_theme_icon(flipped ? CACHED_NAME("Back") : CACHED_NAME("Forward")));
	script_back->set_button_icon(get_editor_theme_icon(flipped ? CACHED_NAME("Forward") : CACHED_NAME("Back")));

	recent_scripts->reset_size();
	toggle_files_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("SidebarLeft")));
	// There is no shrink icon, so the button also says it in words.
	whole_window_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Close")));
}

void DocumentEditorContainer::_connect_editor_signals() {
	EditorNode *editor_node = EditorNode::get_singleton();
	if (is_main_editor) {
		InspectorDock::get_singleton()->connect("request_help", member_callable(this, &DocumentEditorContainer::_help_class_open));
		editor_node->connect("request_help_search", member_callable(this, &DocumentEditorContainer::_help_search));
		editor_node->connect("script_add_function_request", member_callable(this, &DocumentEditorContainer::_add_callback));
		editor_node->connect("distraction_free_mode_changed", member_callable(this, &DocumentEditorContainer::_on_distraction_free_changed));
	}
	editor_node->connect("scene_closed", member_callable(this, &DocumentEditorContainer::_close_builtin_scripts_from_scene));
	editor_node->connect("resource_saved", member_callable(this, &DocumentEditorContainer::_res_saved_callback));
	editor_node->connect("scene_saved", member_callable(this, &DocumentEditorContainer::_scene_saved_callback));
	// A new scene fires child_entered_stage on the scene root, which scene_changed does not.
	editor_node->get_scene_root()->connect("child_entered_stage", member_callable(this, &DocumentEditorContainer::_connect_to_scene).unbind(1));

	FileSystemDock *file_dock = FileSystemDock::get_singleton();
	file_dock->connect("files_moved", member_callable(this, &DocumentEditorContainer::_files_moved));
	file_dock->connect("file_removed", member_callable(this, &DocumentEditorContainer::_file_removed));

	script_split->connect("dragged", member_callable(this, &DocumentEditorContainer::_split_dragged));
	list_split->connect("dragged", member_callable(this, &DocumentEditorContainer::_split_dragged));

	EditorFileSystem::get_singleton()->connect("filesystem_changed", member_callable(this, &DocumentEditorContainer::_update_filenames));
}

void DocumentEditorContainer::_notification(int in_what) {
	const bool entering = in_what == NOTIFICATION_ENTER_STAGE;
	const bool retranslated = entering || in_what == NOTIFICATION_TRANSLATION_CHANGED;
	const bool restyled = retranslated || in_what == NOTIFICATION_LAYOUT_DIRECTION_CHANGED || in_what == NOTIFICATION_THEME_CHANGED;
	if (entering) {
		_apply_editor_settings();
	}
	if (retranslated) {
		_update_filenames();
		_update_online_doc();
	}
	if (restyled) {
		_apply_theme_look();
		return;
	}

	switch (in_what) {
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			EditorSettings *settings = EditorSettings::get_singleton();
			const bool relevant = EditorThemeManager::is_generated_theme_outdated() || settings->check_changed_settings_in_group("interface/editor/fonts") || settings->check_changed_settings_in_group("text_editor") || settings->check_changed_settings_in_group("docks/filesystem");
			if (relevant) {
				_apply_editor_settings();
			}
		} break;

		case NOTIFICATION_START: {
			_connect_editor_signals();
#ifdef ANDROID_ENABLED
			set_frame_enabled(true);
#endif
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			_update_whole_window();
#ifdef ANDROID_ENABLED
			set_frame_enabled(is_visible_in_stage());
#endif
		} break;

#ifdef ANDROID_ENABLED
		case NOTIFICATION_FRAME: {
			if (!is_visible()) {
				break;
			}

			const int kb_height = DisplaySystem::get_singleton()->virtual_keyboard_get_height();
			if (kb_height == last_kb_height) {
				break;
			}

			last_kb_height = kb_height;
			float spacer_height = 0.0f;

			if (EditorNode::get_singleton()->is_portrait()) {
				// Reset virtual_keyboard_spacer and let EditorNode handle resizing in portrait mode.
				virtual_keyboard_spacer->set_custom_minimum_size(Size2());
			} else {
				const float status_bar_height = 28 * EDSCALE;
				const float control_bottom = get_global_position().y + get_size().y;
				const float extra_bottom = get_viewport_rect().size.y - control_bottom;
				spacer_height = float(kb_height) - extra_bottom - status_bar_height;
				spacer_height = fmax(0, spacer_height);
				virtual_keyboard_spacer->set_custom_minimum_size(Size2(0, spacer_height));
				EditorSceneTabs::get_singleton()->set_visible(kb_height == 0);
			}

			// Make sure caret is visible after resize.
			if (TextEditorBase *editor = Object::cast_to<TextEditorBase>(_get_current_editor())) {
				if (CodeTextEditor *code_editor = editor->get_code_editor()) {
					if (CodeEdit *text_editor = code_editor->get_text_editor()) {
						if (text_editor->has_focus()) {
							text_editor->adjust_viewport_to_caret();
						}
					}
				}
			}
		} break;
#endif
		case NOTIFICATION_APPLICATION_FOCUS_IN: {
			if (is_inside_stage()) {
				_test_script_times_on_disk();
				_update_modified_scripts_for_external_editor();
			}
		} break;
	}
}

/**************************************************************************/
/*  document_editor_container_input.cpp                                   */

#include "core/os/keyboard.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/script/syntax_highlighters.h"
#include "editor/script/text_editor.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/code_editor.h"
#include "scene/stage/timer.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/tab_container.h"

int DocumentEditorContainer::script_editor_func_count = 0;
CreateScriptEditorFunc DocumentEditorContainer::script_editor_funcs[DocumentEditorContainer::SCRIPT_EDITOR_FUNC_MAX];

void DocumentEditorContainer::register_create_script_editor_function(CreateScriptEditorFunc in_func_arg) {
	RETURN_IF(script_editor_func_count == SCRIPT_EDITOR_FUNC_MAX);
	script_editor_funcs[script_editor_func_count++] = in_func_arg;
}

void DocumentEditorContainer::register_syntax_highlighter(const Ref<EditorSyntaxHighlighter> &in_syntax_highlighter) {
	RETURN_IF(in_syntax_highlighter.is_null());
	if (syntax_highlighters.has(in_syntax_highlighter)) {
		return;
	}
	syntax_highlighters.push_back(in_syntax_highlighter);
}

void DocumentEditorContainer::unregister_syntax_highlighter(const Ref<EditorSyntaxHighlighter> &in_syntax_highlighter) {
	RETURN_IF(in_syntax_highlighter.is_null());
	syntax_highlighters.erase(in_syntax_highlighter);
}

void DocumentEditorContainer::set_live_auto_reload_running_scripts(bool in_enabled) {
	auto_reload_running_scripts = in_enabled;
}

ScriptEditorBase *DocumentEditorContainer::_get_current_editor() const {
	return Object::cast_to<ScriptEditorBase>(tab_container->get_current_tab_control());
}

bool DocumentEditorContainer::_is_focus_inside() const {
	const Control *focused = get_viewport()->gui_get_focus_owner();
	return focused && (focused == this || is_ancestor_of(focused));
}

void DocumentEditorContainer::input(const Ref<InputEvent> &in_event) {
	// Some mice use the extra buttons for other things, such as push-to-talk, so this can be turned off.
	if (!GET_EDITOR_SETTING("interface/editor/input/mouse_extra_buttons_navigate_history")) {
		return;
	}
	// These buttons are fixed here, because the shortcut dialog cannot give an action a second shortcut.
	const Ref<InputEventMouseButton> click = in_event;
	if (!_is_focus_inside() || click.is_null() || !click->is_pressed() || !is_visible_in_stage()) {
		return;
	}
	const MouseButton button = click->get_button_index();
	if (button == MouseButton::MB_XBUTTON1) {
		_history_back();
	}
	if (button == MouseButton::MB_XBUTTON2) {
		_history_forward();
	}
}

void DocumentEditorContainer::shortcut_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());
	if (!is_visible_in_stage() || !in_event->is_pressed() || !_is_focus_inside()) {
		return;
	}

	if (is_main_editor && ED_IS_SHORTCUT("script_editor/zen_mode", in_event)) {
		_toggle_zen_mode();
		accept_event();
		return;
	}
	if (whole_window && in_event->is_action_pressed(CACHED_NAME("ui_cancel"), false, true)) {
		_toggle_whole_window();
		accept_event();
		return;
	}

	for (const bool backwards : { false, true }) {
		if (ED_IS_SHORTCUT(backwards ? "script_editor/prev_script" : "script_editor/next_script", in_event)) {
			document_list->goto_next_document(backwards);
			accept_event();
		}
	}

	// The first shortcut that matches wins, so the rows keep this order.
	struct Route {
		int option;
		const char *shortcut;
	};
	static const Route routes[] = {
		{ FILE_MENU_CLOSE_OTHER_TABS, "script_editor/close_other_tabs" },
		{ FILE_MENU_CLOSE_TABS_BELOW, "script_editor/close_tabs_below" },
		{ FILE_MENU_CLOSE_DOCS, "script_editor/close_docs" },
		{ FILE_MENU_COPY_PATH, "script_editor/copy_path" },
		{ FILE_MENU_COPY_UID, "script_editor/copy_uid" },
		{ FILE_MENU_SHOW_IN_FILE_SYSTEM, "script_editor/show_in_file_system" },
		{ FILE_MENU_MOVE_UP, "script_editor/move_document_up" },
		{ FILE_MENU_MOVE_DOWN, "script_editor/move_document_down" },
		{ FILE_MENU_SORT, "script_editor/sort_documents" },
	};
	for (const Route &route : routes) {
		if (ED_IS_SHORTCUT(route.shortcut, in_event)) {
			_menu_option(route.option);
			accept_event();
			break;
		}
	}

	if (in_event->is_echo()) {
		return;
	}
	EditorContextMenuPluginManager *plugin_manager = EditorContextMenuPluginManager::get_singleton();
	const Callable plugin_callback = plugin_manager->match_custom_shortcut(EditorContextMenuPlugin::CONTEXT_SLOT_SCRIPT_EDITOR, in_event);
	if (plugin_callback.is_valid()) {
		EditorContextMenuPlugin::OptionsData plugin_data = get_context_data(tab_container->get_current_tab_control());
		plugin_manager->invoke_callback(plugin_callback, plugin_data);
		accept_event();
	}
}

void DocumentEditorContainer::_update_selected_editor_menu() {
	for (ScriptEditorBase::EditMenusBase *menu : editor_menus) {
		menu->set_visible(menu->handles(_get_current_editor()));
	}

	PopupMenu *search_popup = script_search_menu->get_popup();
	search_popup->clear();
	const bool on_help_page = Object::cast_to<EditorHelp>(tab_container->get_current_tab_control()) != nullptr;
	if (on_help_page) {
		struct FindRow {
			int option;
			const char *path;
			const char *label;
			Key keycode;
		};
		static const FindRow find_rows[] = {
			{ HELP_SEARCH_FIND, "script_editor/find", TTRC("Find..."), KeyModifierMask::CMD_OR_CTRL | Key::F },
			{ HELP_SEARCH_FIND_NEXT, "script_editor/find_next", TTRC("Find Next"), Key::F3 },
			{ HELP_SEARCH_FIND_PREVIOUS, "script_editor/find_previous", TTRC("Find Previous"), KeyModifierMask::SHIFT | Key::F3 },
		};
		for (const FindRow &row : find_rows) {
			search_popup->add_shortcut(ED_SHORTCUT(row.path, row.label, row.keycode), row.option);
		}
		search_popup->add_separator();
	}

	// With tabs open the search menu hides, except on a help page that has its own search.
	if (!on_help_page && tab_container->get_tab_count() != 0) {
		script_search_menu->hide();
		return;
	}
	for (const bool replacing : { false, true }) {
		const char *path = replacing ? "editor/replace_in_files" : "editor/find_in_files";
		search_popup->add_shortcut(ED_GET_SHORTCUT(path), replacing ? REPLACE_IN_FILES : SEARCH_IN_FILES);
	}
	script_search_menu->show();
}

void DocumentEditorContainer::ensure_select_current() {
	if (restoring_layout) {
		return;
	}
	if (tab_container->get_current_tab() >= 0) {
		Control *shown = tab_container->get_current_tab_control();
		const Mode shown_mode = _get_tab_mode(shown);
		if (shown_mode != MODE_NONE) {
			last_mode_tab[shown_mode] = shown->get_instance_id();
		}
		ScriptEditorBase *script_tab = _get_current_editor();
		if (TextEditorBase *text_tab = Object::cast_to<TextEditorBase>(script_tab)) {
			text_tab->enable_editor();
		}
		if (script_tab && !grab_focus_block && is_visible_in_stage()) {
			script_tab->ensure_focus();
		}
	}

	_update_find_replace_bar();
	_update_selected_editor_menu();
	_update_online_doc();
	document_list->update_list();
	document_outline->update_outline();
	document_outline->update_visibility();
	_update_document_name_button();
}

void DocumentEditorContainer::_update_find_replace_bar() {
	TextEditorBase *text_tab = Object::cast_to<TextEditorBase>(_get_current_editor());
	if (text_tab) {
		text_tab->set_find_replace_bar(find_replace_bar);
		return;
	}
	find_replace_bar->set_text_edit(nullptr);
	find_replace_bar->hide();
}

void DocumentEditorContainer::_autosave_scripts() {
	save_all_scripts();
}

void DocumentEditorContainer::_update_autosave_timer() {
	if (!autosave_timer->is_inside_stage()) {
		return;
	}
	const float interval_secs = GET_EDITOR_SETTING("text_editor/behavior/files/autosave_interval_secs");
	if (interval_secs <= 0) {
		autosave_timer->stop();
		return;
	}
	autosave_timer->set_wait_time(interval_secs);
	autosave_timer->start();
}

void DocumentEditorContainer::_split_dragged(float) {
	_save_layout();
}

void DocumentEditorContainer::_validation_updated() {
	document_outline->update_outline();
	document_outline->update_visibility();
	document_list->update_list();
}

void DocumentEditorContainer::_set_script_zoom_factor(float in_zoom_factor) {
	zoom_factor = in_zoom_factor;
}

void DocumentEditorContainer::_update_code_editor_zoom_factor(CodeTextEditor *in_code_text_editor) {
	const bool needs_update = in_code_text_editor && in_code_text_editor->is_visible_in_stage() && in_code_text_editor->get_zoom_factor() != zoom_factor;
	if (needs_update) {
		in_code_text_editor->set_zoom_factor(zoom_factor);
	}
}

void DocumentEditorContainer::_calculate_script_name_button_size() {
	const Ref<Font> font = script_name_button->get_theme_font(SCENE_NAME(font), CACHED_NAME("Button"));
	const int font_size = script_name_button->get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Button"));
	const int justification = TextSystem::JUSTIFICATION_WORD_BOUND | TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_SKIP_LAST_LINE | TextSystem::JUSTIFICATION_DO_NOT_SKIP_SINGLE_LINE;
	const TextSystem::Direction direction = TextSystem::Direction(script_name_button->get_text_direction());
	const Vector2 text_size = font->get_string_size(script_name_button->get_text(), script_name_button->get_text_alignment(), -1, font_size, justification, direction, TextSystem::ORIENTATION_HORIZONTAL);

	const Ref<StyleBox> normal_style = script_name_button->get_theme_stylebox(CoreStringName(normal));
	script_name_width = text_size.x + normal_style->get_content_margin(SIDE_LEFT) + normal_style->get_content_margin(SIDE_RIGHT);
	_calculate_script_name_button_ratio();
}

void DocumentEditorContainer::_calculate_script_name_button_ratio() {
	const float available = script_name_button_hbox->get_size().width;
	if (available <= 0) {
		return;
	}
	// A little extra width keeps the name from being trimmed.
	const float name_share = MIN(1, script_name_width / available + 4 / available);
	const float spacer_share = (1 - name_share) / 2;
	script_name_button->set_stretch_ratio(name_share);
	script_name_button_left_spacer->set_stretch_ratio(spacer_share);
	script_name_button_right_spacer->set_stretch_ratio(spacer_share);
}

void DocumentEditorContainer::_update_document_name_button() {
	const int current = tab_container->get_current_tab();
	if (current < 0) {
		script_name_button->hide();
		script_name_button->set_text(String());
		return;
	}
	script_name_button->set_text(tab_container->get_tab_title(current));
	script_name_button->show();
	_calculate_script_name_button_size();
}

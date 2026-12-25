/**************************************************************************/
/*  script_text_editor_input.cpp                                          */

#include "core/input/input.h"
#include "core/math/expression.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/script/script_text_editor.h"
#include "editor/script/script_text_editor_color_rules.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/option_button.h"
#include "scene/ui/popup_menu.h"

namespace ScriptInputRules {

bool is_modifier_only(Key in_key) {
	return in_key == Key::CTRL || in_key == Key::ALT || in_key == Key::SHIFT || in_key == Key::META || in_key == Key::CAPSLOCK;
}

// A line that is an expression turns into its value. Any other line is kept as it is.
String evaluated_line(Expression &io_expression, const String &in_line) {
	if (io_expression.parse(in_line) != OK) {
		return in_line;
	}
	const Variant value = io_expression.execute(Array(), Variant(), false, true);
	if (!io_expression.get_error_text().is_empty()) {
		return in_line;
	}
	const String indent = in_line.substr(0, in_line.length() - in_line.strip_edges(true, false).length());
	return indent + value.get_construct_string();
}

} // namespace ScriptInputRules

void ScriptTextEditor::shortcut_input(const Ref<InputEvent> &in_event) {
	if (!code_editor->is_visible_in_stage() || !in_event->is_pressed() || in_event->is_echo()) {
		return;
	}
	Control *focused = get_viewport()->gui_get_focus_owner();
	if (!focused || (focused != this && !is_ancestor_of(focused))) {
		return;
	}

	if (ED_IS_SHORTCUT("script_text_editor/rename_symbol", in_event)) {
		_edit_option(RENAME_SYMBOL);
		accept_event();
		return;
	}

	EditorContextMenuPluginManager *plugins = EditorContextMenuPluginManager::get_singleton();
	const Callable custom = plugins->match_custom_shortcut(EditorContextMenuPlugin::CONTEXT_SLOT_SCRIPT_EDITOR_CODE, in_event);
	if (custom.is_valid()) {
		plugins->invoke_callback(custom, _get_context_data());
		accept_event();
	}
}

bool ScriptTextEditor::_option_returns_focus(int in_op) const {
	return in_op == EDIT_COMPLETE || in_op == EDIT_TOGGLE_COMMENT || in_op == EDIT_AUTO_INDENT || in_op == EDIT_EVALUATE || in_op == EDIT_CREATE_CODE_REGION || in_op == SHOW_TOOLTIP_AT_CARET;
}

void ScriptTextEditor::_auto_indent() {
	const Ref<Script> script = edited_res;
	if (script.is_null()) {
		return;
	}
	CodeEdit *edit = _edit();
	String text = edit->get_text();
	EditorLanguage *language = script->get_language()->get_editor_language();

	edit->begin_complex_operation();
	edit->begin_multicaret_edit();
	int first = edit->get_line_count() - 1;
	int last = 0;
	if (edit->has_selection()) {
		// Every line with a caret or a selection on it is indented.
		for (Point2i range : edit->get_line_ranges_from_carets()) {
			language->format_code(text, range.x, range.y);
			first = MIN(first, range.x);
			last = MAX(last, range.y);
		}
	} else {
		first = 0;
		last = edit->get_line_count() - 1;
		language->format_code(text, first, last);
	}

	const Vector<String> lines = text.split("\n");
	for (int line = first; line <= last; line++) {
		edit->set_line(line, lines[line]);
	}
	edit->end_multicaret_edit();
	edit->end_complex_operation();
}

void ScriptTextEditor::_evaluate_selection() {
	CodeEdit *edit = _edit();
	Expression expression;
	edit->begin_complex_operation();
	for (int caret = 0; caret < edit->get_caret_count(); caret++) {
		PackedStringArray results;
		for (const String &line : edit->get_selected_text(caret).split("\n")) {
			results.push_back(ScriptInputRules::evaluated_line(expression, line));
		}
		edit->insert_text_at_caret(String("\n").join(results), caret);
	}
	edit->end_complex_operation();
}

// The word under the first caret, or the text it selects. The caller says which one wins.
String ScriptTextEditor::_symbol_at_caret(bool in_prefer_selection) const {
	CodeEdit *edit = _edit();
	const String selected = edit->get_selected_text(0);
	const String word = edit->get_word_under_caret(0);
	if (in_prefer_selection) {
		return selected.is_empty() ? word : selected;
	}
	return word.is_empty() ? selected : word;
}

void ScriptTextEditor::_rename_symbol_at_caret() {
	const String symbol = _symbol_at_caret(false);
	if (symbol.is_empty()) {
		return;
	}
	CodeEdit *edit = _edit();
	const Ref<Script> script = edited_res;
	EditorLanguage::LookupResult result;
	const String code = edit->get_text_with_cursor_char(edit->get_caret_line(0), edit->get_caret_column(0));
	if (script->get_language()->get_editor_language()->lookup_code_for_rename(code, symbol, script->get_path(), result) != OK) {
		return;
	}
	// Symbols that the engine defines cannot be renamed.
	if (result.script_path.is_empty()) {
		return;
	}
	ScriptEditor::get_singleton()->rename_symbol(symbol, result);
}

void ScriptTextEditor::_request_help_at_caret() {
	const String topic = _symbol_at_caret(true);
	if (!topic.is_empty()) {
		emit_signal(CACHED_NAME("request_help"), topic);
	}
}

void ScriptTextEditor::_lookup_symbol_at_caret() {
	const String symbol = _symbol_at_caret(false);
	if (!symbol.is_empty()) {
		_lookup_symbol(symbol, _edit()->get_caret_line(0), _edit()->get_caret_column(0));
	}
}

void ScriptTextEditor::_edit_option_of_plugin(int in_op) {
	if (CodeEditorBase::_edit_option(in_op) || in_op < EditorContextMenuPlugin::BASE_ID) {
		return;
	}
	EditorContextMenuPluginManager::get_singleton()->activate_custom_option(EditorContextMenuPlugin::CONTEXT_SLOT_SCRIPT_EDITOR_CODE, in_op);
}

bool ScriptTextEditor::_edit_option(int in_op) {
	CodeEdit *edit = _edit();
	edit->apply_ime();
	if (_option_returns_focus(in_op)) {
		member_callable((Control *)edit, &Control::grab_focus).call_deferred(false);
	}

	switch (in_op) {
		case EDIT_PICK_COLOR:
			_open_picker();
			break;
		case EDIT_COMPLETE:
			edit->request_code_completion(true);
			break;
		case EDIT_CREATE_CODE_REGION:
			edit->create_code_region();
			break;
		case EDIT_TOGGLE_COMMENT:
			_edit_option_toggle_inline_comment();
			break;
		case EDIT_AUTO_INDENT:
			_auto_indent();
			break;
		case EDIT_EVALUATE:
			_evaluate_selection();
			break;
		case SEARCH_LOCATE_FUNCTION:
			quick_open->popup_dialog(get_functions());
			break;
		case SHOW_TOOLTIP_AT_CARET:
			_show_symbol_tooltip(edit->get_word_under_caret(), edit->get_caret_line(), edit->get_caret_column(), true);
			break;
		case HELP_CONTEXTUAL:
			_request_help_at_caret();
			break;
		case LOOKUP_SYMBOL:
			_lookup_symbol_at_caret();
			break;
		case RENAME_SYMBOL:
			_rename_symbol_at_caret();
			break;
		default:
			_edit_option_of_plugin(in_op);
	}
	return true;
}

void ScriptTextEditor::_edit_option_toggle_inline_comment() {
	const Ref<Script> script = edited_res;
	if (script.is_null()) {
		return;
	}
	// A delimiter that has no closing part marks the rest of a line, which is what toggling needs.
	String delimiter = "#";
	const Vector<String> candidates = script->get_language()->get_comment_delimiters();
	for (int i = 0; i < candidates.size(); i++) {
		if (!candidates[i].contains_char(' ')) {
			delimiter = candidates[i];
			break;
		}
	}
	code_editor->toggle_inline_comment(delimiter);
}

void ScriptTextEditor::_restart_hover_timer(const Point2 &in_mouse) {
	CodeEdit *edit = _edit();
	Vector2i mouse = in_mouse;
	if (edit->is_layout_rtl()) {
		mouse.x = edit->get_size().x - mouse.x;
	}
	const Point2i before = hover_tooltip_pos;
	hover_tooltip_pos = edit->get_line_column_at_pos(mouse, false, false);
	if (hover_tooltip_pos != before) {
		hover_tooltip_timer->start();
	}
}

void ScriptTextEditor::_on_hover_tooltip_timer_timeout() {
	CodeEdit *edit = _edit();
	const String word = edit->get_lookup_word(hover_tooltip_pos.y, hover_tooltip_pos.x);
	const int line = hover_tooltip_pos.y;
	const int column = hover_tooltip_pos.x;

	const bool over_completion = edit->get_code_completion_selected_index() != -1 && edit->get_code_completion_rect().has_point(get_local_mouse_position());
	if (line < 0 || column < 0 || Input::get_singleton()->is_anything_pressed() || over_completion) {
		return;
	}
	_show_symbol_tooltip(word, line, column, false);
}

int ScriptTextEditor::_caret_for_context_menu(int in_line, int in_column) {
	CodeEdit *edit = _edit();
	edit->set_move_caret_on_right_click_enabled(GET_EDITOR_SETTING("text_editor/behavior/navigation/move_caret_on_right_click"));
	if (!edit->is_move_caret_on_right_click_enabled()) {
		return -1;
	}
	const int clicked = edit->get_selection_at_line_column(in_line, in_column, true);
	if (clicked >= 0) {
		return clicked;
	}
	// A click outside every selection moves the single caret there.
	edit->deselect();
	edit->remove_secondary_carets();
	edit->set_caret_line(in_line, false, false, -1);
	edit->set_caret_column(in_column);
	return 0;
}

ScriptTextEditor::SymbolMenuState ScriptTextEditor::_symbol_menu_state(const String &in_word) {
	SymbolMenuState state;
	const bool is_global_class = ScriptSystem::is_global_class(in_word);
	if (is_global_class || in_word.is_resource_file()) {
		state.open_docs = true;
		state.allow_rename = is_global_class;
		return state;
	}
	const Ref<Script> script = edited_res;
	EditorLanguage::LookupResult result;
	const Error lookup = script->get_language()->get_editor_language()->lookup_code(_edit()->get_text_for_symbol_lookup(), in_word, script->get_path(), _scene_node_using_script(), result);
	if (lookup == OK) {
		state.open_docs = true;
		state.allow_rename = !result.script_path.is_empty();
	}
	return state;
}

// Points the inline color picker at the color literal under the click, if there is one.
bool ScriptTextEditor::_aim_picker_at(int in_line, int in_column, const Point2 &in_menu_position) {
	for (const ScriptColorRules::Literal &literal : ScriptColorRules::find_literals(_edit()->get_line(in_line))) {
		if (in_column < literal.column || in_column > literal.last_column) {
			continue;
		}
		inline_color.picker->set_pick_color(literal.color);
		inline_color.line = in_line;
		inline_color.start = literal.column;
		inline_color.end = literal.last_column;
		_update_color_constructor_options();
		inline_color.forms->select(int(literal.form));
		inline_color.popup->set_position(get_screen_position() + in_menu_position);
		return true;
	}
	return false;
}

void ScriptTextEditor::_open_context_menu(const Point2 &in_position) {
	CodeEdit *edit = _edit();
	edit->apply_ime();

	const Point2i spot = edit->get_line_column_at_pos(in_position);
	const int line = spot.y;
	const int column = spot.x;
	const int caret = _caret_for_context_menu(line, column);

	String word = edit->get_lookup_word(line, column);
	if (word.is_empty()) {
		word = edit->get_word_under_caret(caret);
	}
	if (word.is_empty()) {
		word = edit->get_selected_text(caret);
	}

	const SymbolMenuState symbol = _symbol_menu_state(word);
	MenuState menu;
	menu.selection = edit->has_selection();
	menu.color = _aim_picker_at(line, column, in_position);
	menu.foldable = edit->can_fold_line(line) || edit->is_line_folded(line);
	menu.open_docs = symbol.open_docs;
	menu.allow_rename = symbol.allow_rename;
	menu.position = in_position;
	_make_ste_context_menu(menu);
}

// Where the menu opens when the event asks for it: a right click, or the menu key at the caret.
bool ScriptTextEditor::_menu_position_for(const Ref<InputEvent> &in_event, Point2 &out_position) {
	CodeEdit *edit = _edit();
	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && button->get_button_index() == MouseButton::RIGHT && button->is_pressed()) {
		out_position = button->get_global_position() - edit->get_global_position();
		return true;
	}
	const Ref<InputEventKey> key = in_event;
	if (key.is_valid() && key->is_action("ui_menu", true)) {
		edit->adjust_viewport_to_caret(0);
		out_position = edit->get_caret_draw_pos(0);
		return true;
	}
	return false;
}

void ScriptTextEditor::_text_edit_gui_input(const Ref<InputEvent> &in_ev) {
	Point2 menu_position;
	const bool wants_menu = _menu_position_for(in_ev, menu_position);

	const Ref<InputEventMouseMotion> motion = in_ev;
	if (!wants_menu && motion.is_valid() && in_ev->get_device() != InputEvent::DEVICE_ID_EMULATION) {
		_restart_hover_timer(motion->get_position());
	}

	// Typing cancels a waiting tooltip, as it does in the code edit. A modifier alone does not.
	const Ref<InputEventKey> key = in_ev;
	if (key.is_valid() && key->is_pressed() && !ScriptInputRules::is_modifier_only(key->get_keycode())) {
		hover_tooltip_timer->stop();
	}
	if (wants_menu) {
		_open_context_menu(menu_position);
	}
}

void ScriptTextEditor::_add_selection_menu_items() {
	context_menu->add_shortcut(ED_GET_SHORTCUT("script_text_editor/evaluate_selection"), EDIT_EVALUATE);
	_popup_move_item(EDIT_TO_LOWERCASE, context_menu);
	context_menu->add_shortcut(ED_GET_SHORTCUT("script_text_editor/create_code_region"), EDIT_CREATE_CODE_REGION);
	_popup_move_item(EDIT_EVALUATE, context_menu);
}

void ScriptTextEditor::_add_symbol_menu_items(const MenuState &in_state) {
	context_menu->add_separator();
	if (in_state.open_docs) {
		context_menu->add_shortcut(ED_GET_SHORTCUT("script_text_editor/goto_symbol"), LOOKUP_SYMBOL);
	}
	if (in_state.allow_rename) {
		context_menu->add_shortcut(ED_GET_SHORTCUT("script_text_editor/rename_symbol"), RENAME_SYMBOL);
		context_menu->set_item_text(-1, TTR("Rename Symbol (Experimental)"));
	}
	if (in_state.color) {
		context_menu->add_item(TTRC("Pick Color"), EDIT_PICK_COLOR);
	}
}

void ScriptTextEditor::_make_ste_context_menu(const MenuState &in_state) {
	CodeEditorBase::_make_context_menu(in_state.selection, in_state.foldable, in_state.position, false);
	if (in_state.selection) {
		_add_selection_menu_items();
	}
	if (in_state.color || in_state.open_docs) {
		_add_symbol_menu_items(in_state);
	}

	EditorContextMenuPluginManager *plugins = EditorContextMenuPluginManager::get_singleton();
	if (plugins->has_plugins_for_slot(EditorContextMenuPlugin::CONTEXT_SLOT_SCRIPT_EDITOR_CODE)) {
		plugins->add_options_from_plugins(context_menu, EditorContextMenuPlugin::CONTEXT_SLOT_SCRIPT_EDITOR_CODE, _get_context_data());
	}
	_show_context_menu(in_state.position);
}

Dictionary ScriptTextEditor::_get_context_data() const {
	EditorContextMenuPlugin::OptionsData options;
	options["code_edit"] = _edit();
	options["file_path"] = get_edited_resource()->get_path();
	return options;
}

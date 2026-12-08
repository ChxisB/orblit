/**************************************************************************/
/*  script_editor_base.cpp                                                */

#include "script_editor_base.h"

#include "core/io/json.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/script/find_in_files.h"
#include "editor/script/script_editor_navigation_marker.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/script/syntax_highlighters.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/code_snippet_tool.h"
#include "scene/resources/shader.h"
#include "scene/resources/shader_include.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/split_container.h"
#include "systems/display/display_system.h"

void ScriptEditorBase::register_members() {
	ADD_SIGNAL(MethodInfo("name_changed"));

	// First use in TextEditorBase.
	ADD_SIGNAL(MethodInfo("_validation_updated"));
	ClassRegistry::bind_method(D_METHOD("add_syntax_highlighter", "highlighter"), &ScriptEditorBase::add_syntax_highlighter);
	ClassRegistry::bind_method(D_METHOD("get_base_editor"), &ScriptEditorBase::get_base_editor);

	// First use in ScriptTextEditor.
	ADD_SIGNAL(MethodInfo("_request_save_new_history", PropertyInfo(Variant::DICTIONARY, "state")));
	ADD_SIGNAL(MethodInfo("_request_save_previous_state", PropertyInfo(Variant::DICTIONARY, "state")));
	ADD_SIGNAL(MethodInfo("request_help", PropertyInfo(Variant::STRING, "topic")));
	ADD_SIGNAL(MethodInfo("request_open_script_at_line", PropertyInfo(Variant::OBJECT, "script"), PropertyInfo(Variant::INT, "line")));
	ADD_SIGNAL(MethodInfo("go_to_help", PropertyInfo(Variant::STRING, "what")));
	ADD_SIGNAL(MethodInfo("go_to_method", PropertyInfo(Variant::OBJECT, "script"), PropertyInfo(Variant::STRING, "method")));
}

String ScriptEditorBase::get_document_name() const {
	String name;

	name = edited_res->get_path().get_file();
	if (name.is_empty()) {
		// This appears for newly created built-in text_files before saving the scene.
		name = TTR("[unsaved]");
	} else if (edited_res->is_built_in()) {
		const String &text_file_name = edited_res->get_name();
		if (!text_file_name.is_empty()) {
			// If the built-in text_file has a custom resource name defined,
			// display the built-in text_file name as follows: `ResourceName (scene_file.oscn)`
			name = vformat("%s (%s)", text_file_name, name.get_slice("::", 0));
		}
	}

	return name;
}

Ref<Texture2D> ScriptEditorBase::get_theme_icon() {
	return EditorNode::get_singleton()->get_object_icon(edited_res.ptr());
}

void ScriptEditorBase::tag_saved_version() {
	edited_file_data.last_modified_time = FileAccess::get_modified_time(edited_file_data.path);
}

//// TextEditorBase

TextEditorBase *TextEditorBase::EditMenus::_get_active_editor() {
	if (document_editor_container) {
		return Object::cast_to<TextEditorBase>(document_editor_container->get_current_editor());
	}
	return nullptr;
}

void TextEditorBase::EditMenus::_edit_option(int in_op) {
	TextEditorBase *script_text_editor = _get_active_editor();
	RETURN_IF_NULL(script_text_editor);
	script_text_editor->_edit_option(in_op);
}

void TextEditorBase::EditMenus::_prepare_edit_menu() {
	TextEditorBase *script_text_editor = _get_active_editor();
	RETURN_IF_NULL(script_text_editor);
	const CodeEdit *tx = script_text_editor->code_editor->get_text_editor();
	PopupMenu *popup = edit_menu->get_popup();
	popup->set_item_disabled(popup->get_item_index(EDIT_UNDO), !tx->has_undo());
	popup->set_item_disabled(popup->get_item_index(EDIT_REDO), !tx->has_redo());
}

void TextEditorBase::EditMenus::_update_highlighter_menu() {
	TextEditorBase *script_text_editor = _get_active_editor();
	RETURN_IF_NULL(script_text_editor);

	Ref<EditorSyntaxHighlighter> current_highlighter = script_text_editor->get_code_editor()->get_text_editor()->get_syntax_highlighter();
	highlighter_menu->clear();
	for (const Ref<EditorSyntaxHighlighter> &highlighter : script_text_editor->highlighters) {
		highlighter_menu->add_radio_check_item(highlighter->_get_name());
		highlighter_menu->set_item_checked(-1, highlighter == current_highlighter);
	}
}

void TextEditorBase::EditMenus::_change_syntax_highlighter(int in_idx_arg) {
	TextEditorBase *script_text_editor = _get_active_editor();
	RETURN_IF_NULL(script_text_editor);
	RETURN_IF_BAD_INDEX(in_idx_arg, (int)script_text_editor->highlighters.size());
	script_text_editor->set_syntax_highlighter(script_text_editor->highlighters[in_idx_arg]);
}

void TextEditorBase::EditMenus::_update_bookmark_list() {
	bookmarks_menu->clear();
	bookmarks_menu->reset_size();

	bookmarks_menu->add_shortcut(ED_GET_SHORTCUT("script_text_editor/toggle_bookmark"), BOOKMARK_TOGGLE);
	bookmarks_menu->add_shortcut(ED_GET_SHORTCUT("script_text_editor/remove_all_bookmarks"), BOOKMARK_REMOVE_ALL);
	bookmarks_menu->add_shortcut(ED_GET_SHORTCUT("script_text_editor/goto_next_bookmark"), BOOKMARK_GOTO_NEXT);
	bookmarks_menu->add_shortcut(ED_GET_SHORTCUT("script_text_editor/goto_previous_bookmark"), BOOKMARK_GOTO_PREV);

	TextEditorBase *script_text_editor = _get_active_editor();
	if (script_text_editor == nullptr) {
		return;
	}

	PackedInt32Array bookmark_list = script_text_editor->code_editor->get_text_editor()->get_bookmarked_lines();
	if (bookmark_list.is_empty()) {
		return;
	}

	bookmarks_menu->add_separator();

	for (int32_t bookmark : bookmark_list) {
		// Strip edges to remove spaces or tabs.
		// Also replace any tabs by spaces, since we can't print tabs in the menu.
		String line = script_text_editor->code_editor->get_text_editor()->get_line(bookmark).replace("\t", "  ").strip_edges();

		// Limit the size of the line if too big.
		if (line.length() > 50) {
			line = line.substr(0, 50);
		}

		bookmarks_menu->add_item(String::num_int64(bookmark + 1) + " - `" + line + "`");
		bookmarks_menu->set_item_metadata(-1, bookmark);
	}
}

void TextEditorBase::EditMenus::_bookmark_item_pressed(int in_idx_arg) {
	TextEditorBase *script_text_editor = _get_active_editor();
	RETURN_IF_NULL(script_text_editor);
	if (in_idx_arg < 4) { // Any item before the separator.
		script_text_editor->_edit_option(bookmarks_menu->get_item_id(in_idx_arg));
	} else {
		ScriptEditorNavigationMarker::get_singleton()->locate_begin();
		script_text_editor->goto_line_centered(bookmarks_menu->get_item_metadata(in_idx_arg));
		ScriptEditorNavigationMarker::get_singleton()->locate_end();
	}
}

TextEditorBase::EditMenus::EditMenus(DocumentEditorContainer *in_document_editor_container) {
	document_editor_container = in_document_editor_container;

	edit_menu = heap_new(MenuButton);
	edit_menu->set_flat(false);
	edit_menu->set_theme_type_variation("FlatMenuButton");
	edit_menu->set_text(TTRC("Edit"));
	edit_menu->set_switch_on_hover(true);

	add_child(edit_menu);
	edit_menu->connect("about_to_popup", member_callable(this, &EditMenus::_prepare_edit_menu));
	edit_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("ui_undo"), EDIT_UNDO);
	edit_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("ui_redo"), EDIT_REDO);
	edit_menu->get_popup()->add_separator();
	edit_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("ui_cut"), EDIT_CUT);
	edit_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("ui_copy"), EDIT_COPY);
	edit_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("ui_paste"), EDIT_PASTE);
	edit_menu->get_popup()->add_separator();
	edit_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("ui_text_select_all"), EDIT_SELECT_ALL);
	edit_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_text_editor/duplicate_selection"), EDIT_DUPLICATE_SELECTION);
	edit_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_text_editor/duplicate_lines"), EDIT_DUPLICATE_LINES);
	edit_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_text_editor/toggle_word_wrap"), EDIT_TOGGLE_WORD_WRAP);
	edit_menu->get_popup()->add_separator();
	edit_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_text_editor/insert_snippet"), EDIT_INSERT_SNIPPET);
	edit_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_text_editor/save_snippet"), EDIT_SAVE_SNIPPET);
	edit_menu->get_popup()->add_separator();
	{
		edit_menu_line = heap_new(PopupMenu);
		edit_menu_line->add_shortcut(ED_GET_SHORTCUT("script_text_editor/move_up"), EDIT_MOVE_LINE_UP);
		edit_menu_line->add_shortcut(ED_GET_SHORTCUT("script_text_editor/move_down"), EDIT_MOVE_LINE_DOWN);
		edit_menu_line->add_shortcut(ED_GET_SHORTCUT("script_text_editor/indent"), EDIT_INDENT);
		edit_menu_line->add_shortcut(ED_GET_SHORTCUT("script_text_editor/unindent"), EDIT_UNINDENT);
		edit_menu_line->add_shortcut(ED_GET_SHORTCUT("script_text_editor/delete_line"), EDIT_DELETE_LINE);
		edit_menu_line->add_shortcut(ED_GET_SHORTCUT("script_text_editor/join_lines"), EDIT_JOIN_LINES);
		edit_menu_line->connect(SCENE_NAME(id_pressed), member_callable(this, &EditMenus::_edit_option));
		edit_menu->get_popup()->add_submenu_entity_item(TTRC("Line"), edit_menu_line);
	}
	{
		edit_menu_fold = heap_new(PopupMenu);
		edit_menu_fold->add_shortcut(ED_GET_SHORTCUT("script_text_editor/toggle_fold_line"), EDIT_TOGGLE_FOLD_LINE);
		edit_menu_fold->add_shortcut(ED_GET_SHORTCUT("script_text_editor/fold_all_lines"), EDIT_FOLD_ALL_LINES);
		edit_menu_fold->add_shortcut(ED_GET_SHORTCUT("script_text_editor/unfold_all_lines"), EDIT_UNFOLD_ALL_LINES);
		edit_menu_fold->connect(SCENE_NAME(id_pressed), member_callable(this, &EditMenus::_edit_option));
		edit_menu->get_popup()->add_submenu_entity_item(TTRC("Folding"), edit_menu_fold);
	}
	edit_menu->get_popup()->add_separator();
	edit_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_text_editor/trim_trailing_whitespace"), EDIT_TRIM_TRAILING_WHITESAPCE);
	edit_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_text_editor/trim_final_newlines"), EDIT_TRIM_FINAL_NEWLINES);
	{
		edit_menu_convert_indent = heap_new(PopupMenu);
		edit_menu_convert_indent->add_shortcut(ED_GET_SHORTCUT("script_text_editor/convert_indent_to_spaces"), EDIT_CONVERT_INDENT_TO_SPACES);
		edit_menu_convert_indent->add_shortcut(ED_GET_SHORTCUT("script_text_editor/convert_indent_to_tabs"), EDIT_CONVERT_INDENT_TO_TABS);
		edit_menu_convert_indent->connect(SCENE_NAME(id_pressed), member_callable(this, &EditMenus::_edit_option));
		edit_menu->get_popup()->add_submenu_entity_item(TTRC("Indentation"), edit_menu_convert_indent);
	}
	edit_menu->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &EditMenus::_edit_option));
	edit_menu->get_popup()->add_separator();
	{
		edit_menu_convert = heap_new(PopupMenu);
		edit_menu_convert->add_shortcut(ED_GET_SHORTCUT("script_text_editor/convert_to_uppercase"), EDIT_TO_UPPERCASE);
		edit_menu_convert->add_shortcut(ED_GET_SHORTCUT("script_text_editor/convert_to_lowercase"), EDIT_TO_LOWERCASE);
		edit_menu_convert->add_shortcut(ED_GET_SHORTCUT("script_text_editor/capitalize"), EDIT_CAPITALIZE);
		edit_menu_convert->connect(SCENE_NAME(id_pressed), member_callable(this, &EditMenus::_edit_option));
		edit_menu->get_popup()->add_submenu_entity_item(TTRC("Convert Case"), edit_menu_convert);
	}
	highlighter_menu = heap_new(PopupMenu);
	edit_menu->get_popup()->add_submenu_entity_item(TTRC("Syntax Highlighter"), highlighter_menu);

	highlighter_menu->connect("about_to_popup", member_callable(this, &EditMenus::_update_highlighter_menu));
	highlighter_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &EditMenus::_change_syntax_highlighter));

	search_menu = heap_new(MenuButton);
	search_menu->set_flat(false);
	search_menu->set_theme_type_variation("FlatMenuButton");
	search_menu->set_text(TTRC("Search"));
	search_menu->set_switch_on_hover(true);

	add_child(search_menu);
	search_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_text_editor/find"), SEARCH_FIND);
	search_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_text_editor/find_next"), SEARCH_FIND_NEXT);
	search_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_text_editor/find_previous"), SEARCH_FIND_PREV);
	search_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_text_editor/replace"), SEARCH_REPLACE);
	search_menu->get_popup()->add_separator();
	search_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("editor/find_in_files"), SEARCH_IN_FILES);
	search_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("editor/replace_in_files"), REPLACE_IN_FILES);
	search_menu->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &EditMenus::_edit_option));

	goto_menu = heap_new(MenuButton);
	goto_menu->set_flat(false);
	goto_menu->set_theme_type_variation("FlatMenuButton");
	goto_menu->set_text(TTRC("Go To"));
	goto_menu->set_switch_on_hover(true);
	add_child(goto_menu);
	goto_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_text_editor/goto_line"), SEARCH_GOTO_LINE);
	goto_menu->get_popup()->add_separator();

	bookmarks_menu = heap_new(PopupMenu);
	goto_menu->get_popup()->add_submenu_entity_item(TTRC("Bookmarks"), bookmarks_menu);
	bookmarks_menu->connect("about_to_popup", member_callable(this, &EditMenus::_update_bookmark_list));
	bookmarks_menu->connect("index_pressed", member_callable(this, &EditMenus::_bookmark_item_pressed));

	goto_menu->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &EditMenus::_edit_option));

	// Update immediately for shortcuts.
	_update_bookmark_list();
}

void TextEditorBase::_make_context_menu(bool in_selection, bool in_foldable, const Vector2 &in_position, bool in_show) {
	context_menu->clear();
	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_EMOJI_AND_SYMBOL_PICKER)) {
		context_menu->add_item(TTRC("Emoji & Symbols"), EDIT_EMOJI_AND_SYMBOL);
		context_menu->add_separator();
	}
	context_menu->add_shortcut(ED_GET_SHORTCUT("ui_undo"), EDIT_UNDO);
	context_menu->add_shortcut(ED_GET_SHORTCUT("ui_redo"), EDIT_REDO);
	context_menu->add_separator();
	context_menu->add_shortcut(ED_GET_SHORTCUT("ui_cut"), EDIT_CUT);
	context_menu->add_shortcut(ED_GET_SHORTCUT("ui_copy"), EDIT_COPY);
	context_menu->add_shortcut(ED_GET_SHORTCUT("ui_paste"), EDIT_PASTE);
	context_menu->add_separator();
	context_menu->add_shortcut(ED_GET_SHORTCUT("ui_text_select_all"), EDIT_SELECT_ALL);
	context_menu->add_separator();
	context_menu->add_shortcut(ED_GET_SHORTCUT("script_text_editor/indent"), EDIT_INDENT);
	context_menu->add_shortcut(ED_GET_SHORTCUT("script_text_editor/unindent"), EDIT_UNINDENT);
	context_menu->add_shortcut(ED_GET_SHORTCUT("script_text_editor/toggle_bookmark"), BOOKMARK_TOGGLE);

	if (in_selection) {
		context_menu->add_separator();
		context_menu->add_shortcut(ED_GET_SHORTCUT("script_text_editor/convert_to_uppercase"), EDIT_TO_UPPERCASE);
		context_menu->add_shortcut(ED_GET_SHORTCUT("script_text_editor/convert_to_lowercase"), EDIT_TO_LOWERCASE);
	}

	if (in_foldable) {
		context_menu->add_shortcut(ED_GET_SHORTCUT("script_text_editor/toggle_fold_line"), EDIT_TOGGLE_FOLD_LINE);
	}

	if (in_show) {
		_show_context_menu(in_position);
	}
}

void TextEditorBase::_show_context_menu(const Vector2 &in_position) {
	const CodeEdit *tx = code_editor->get_text_editor();
	context_menu->set_item_disabled(context_menu->get_item_index(EDIT_UNDO), !tx->has_undo());
	context_menu->set_item_disabled(context_menu->get_item_index(EDIT_REDO), !tx->has_redo());

	context_menu->set_position(get_screen_position() + in_position);
	context_menu->reset_size();
	context_menu->popup();
}

void TextEditorBase::_text_edit_gui_input(const Ref<InputEvent> &in_ev) {
	Ref<InputEventMouseButton> mb = in_ev;

	if (mb.is_valid()) {
		if (mb->get_button_index() == MouseButton::RIGHT) {
			CodeEdit *tx = code_editor->get_text_editor();

			tx->apply_ime();

			Point2i pos = tx->get_line_column_at_pos(mb->get_global_position() - tx->get_global_position());
			int row = pos.y;
			int col = pos.x;

			tx->set_move_caret_on_right_click_enabled(GET_EDITOR_SETTING("text_editor/behavior/navigation/move_caret_on_right_click"));

			if (tx->is_move_caret_on_right_click_enabled()) {
				tx->remove_secondary_carets();
				if (tx->has_selection()) {
					int from_line = tx->get_selection_from_line();
					int to_line = tx->get_selection_to_line();
					int from_column = tx->get_selection_from_column();
					int to_column = tx->get_selection_to_column();

					if (row < from_line || row > to_line || (row == from_line && col < from_column) || (row == to_line && col > to_column)) {
						// Right click is outside the selected text.
						tx->deselect();
					}
				}
				if (!tx->has_selection()) {
					tx->set_caret_line(row, true, false, -1);
					tx->set_caret_column(col);
				}
			}

			if (!mb->is_pressed()) {
				bool can_fold = tx->can_fold_line(row);
				bool is_folded = tx->is_line_folded(row);
				_make_context_menu(tx->has_selection(), can_fold || is_folded, get_local_mouse_position());
			}
		}
	}

	Ref<InputEventKey> k = in_ev;
	if (k.is_valid() && k->is_pressed() && k->is_action("ui_menu", true)) {
		CodeEdit *tx = code_editor->get_text_editor();
		int line = tx->get_caret_line();
		tx->adjust_viewport_to_caret();
		bool can_fold = tx->can_fold_line(line);
		bool is_folded = tx->is_line_folded(line);
		_make_context_menu(tx->has_selection(0), can_fold || is_folded, (get_global_transform().inverse() * tx->get_global_transform()).xform(tx->get_caret_draw_pos(0)));
		context_menu->grab_focus();
	}
}

bool TextEditorBase::_edit_option(int in_op) {
	CodeEdit *tx = code_editor->get_text_editor();
	tx->apply_ime();

	switch (in_op) {
		case EDIT_UNDO:
		case EDIT_REDO:
		case EDIT_CUT:
		case EDIT_COPY:
		case EDIT_PASTE:
		case EDIT_SELECT_ALL:
		case EDIT_TRIM_TRAILING_WHITESAPCE:
		case EDIT_TRIM_FINAL_NEWLINES:
		case EDIT_CONVERT_INDENT_TO_SPACES:
		case EDIT_CONVERT_INDENT_TO_TABS:
		case EDIT_MOVE_LINE_UP:
		case EDIT_MOVE_LINE_DOWN:
		case EDIT_INDENT:
		case EDIT_UNINDENT:
		case EDIT_DELETE_LINE:
		case EDIT_JOIN_LINES:
		case EDIT_DUPLICATE_SELECTION:
		case EDIT_DUPLICATE_LINES:
		case EDIT_TO_UPPERCASE:
		case EDIT_TO_LOWERCASE:
		case EDIT_CAPITALIZE:
		case EDIT_TOGGLE_FOLD_LINE:
		case EDIT_FOLD_ALL_LINES:
		case EDIT_TOGGLE_WORD_WRAP:
		case EDIT_UNFOLD_ALL_LINES:
		case EDIT_EMOJI_AND_SYMBOL:
		case EDIT_INSERT_SNIPPET:
		case SEARCH_FIND_NEXT:
		case SEARCH_FIND_PREV:
		case BOOKMARK_TOGGLE:
		case BOOKMARK_GOTO_NEXT:
		case BOOKMARK_GOTO_PREV:
		case BOOKMARK_REMOVE_ALL: {
			member_callable((Control *)tx, &Control::grab_focus).call_deferred(false);
		}
	}

	switch (in_op) {
		case EDIT_UNDO: {
			tx->undo();
		} break;
		case EDIT_REDO: {
			tx->redo();
		} break;
		case EDIT_CUT: {
			tx->cut();
		} break;
		case EDIT_COPY: {
			tx->copy();
		} break;
		case EDIT_PASTE: {
			tx->paste();
		} break;
		case EDIT_SELECT_ALL: {
			tx->select_all();
		} break;
		case EDIT_MOVE_LINE_UP: {
			tx->move_lines_up();
		} break;
		case EDIT_MOVE_LINE_DOWN: {
			tx->move_lines_down();
		} break;
		case EDIT_INDENT: {
			tx->indent_lines();
		} break;
		case EDIT_UNINDENT: {
			tx->unindent_lines();
		} break;
		case EDIT_DELETE_LINE: {
			tx->delete_lines();
		} break;
		case EDIT_JOIN_LINES: {
			tx->join_lines();
		} break;
		case EDIT_DUPLICATE_SELECTION: {
			tx->duplicate_selection();
		} break;
		case EDIT_DUPLICATE_LINES: {
			tx->duplicate_lines();
		} break;
		case EDIT_TRIM_TRAILING_WHITESAPCE: {
			trim_trailing_whitespace();
		} break;
		case EDIT_TRIM_FINAL_NEWLINES: {
			trim_final_newlines();
		} break;
		case EDIT_CONVERT_INDENT_TO_SPACES: {
			code_editor->set_indent_using_spaces(true);
			convert_indent();
		} break;
		case EDIT_CONVERT_INDENT_TO_TABS: {
			code_editor->set_indent_using_spaces(false);
			convert_indent();
		} break;
		case EDIT_TO_UPPERCASE: {
			_convert_case(CodeTextEditor::UPPER);
		} break;
		case EDIT_TO_LOWERCASE: {
			_convert_case(CodeTextEditor::LOWER);
		} break;
		case EDIT_CAPITALIZE: {
			_convert_case(CodeTextEditor::CAPITALIZE);
		} break;
		case EDIT_TOGGLE_WORD_WRAP: {
			TextEdit::LineWrappingMode wrap = tx->get_line_wrapping_mode();
			tx->set_line_wrapping_mode(wrap == TextEdit::LINE_WRAPPING_BOUNDARY ? TextEdit::LINE_WRAPPING_NONE : TextEdit::LINE_WRAPPING_BOUNDARY);
		} break;
		case SEARCH_FIND: {
			code_editor->get_find_replace_bar()->popup_search();
		} break;
		case SEARCH_FIND_NEXT: {
			code_editor->get_find_replace_bar()->search_next();
		} break;
		case SEARCH_FIND_PREV: {
			code_editor->get_find_replace_bar()->search_prev();
		} break;
		case SEARCH_REPLACE: {
			code_editor->get_find_replace_bar()->popup_replace();
		} break;
		case SEARCH_IN_FILES:
		case REPLACE_IN_FILES: {
			String selected_text = tx->get_selected_text();
			FindInFiles::get_singleton()->open_dock(selected_text, in_op == REPLACE_IN_FILES);
		} break;
		case SEARCH_GOTO_LINE: {
			goto_line_popup->popup_find_line(code_editor);
		} break;
		case BOOKMARK_TOGGLE: {
			code_editor->toggle_bookmark();
		} break;
		case BOOKMARK_GOTO_NEXT: {
			ScriptEditorNavigationMarker::get_singleton()->locate_begin();
			code_editor->goto_next_bookmark();
			ScriptEditorNavigationMarker::get_singleton()->locate_end();
		} break;
		case BOOKMARK_GOTO_PREV: {
			ScriptEditorNavigationMarker::get_singleton()->locate_begin();
			code_editor->goto_prev_bookmark();
			ScriptEditorNavigationMarker::get_singleton()->locate_end();
		} break;
		case BOOKMARK_REMOVE_ALL: {
			code_editor->remove_all_bookmarks();
		} break;
		case EDIT_EMOJI_AND_SYMBOL: {
			tx->show_emoji_and_symbol_picker();
		} break;
		case EDIT_INSERT_SNIPPET: {
			code_editor->get_snippet_tool()->show_menu();
		} break;
		case EDIT_SAVE_SNIPPET: {
			code_editor->get_snippet_tool()->ask_name();
		} break;
		case EDIT_TOGGLE_FOLD_LINE: {
			tx->toggle_foldable_lines_at_carets();
		} break;
		case EDIT_FOLD_ALL_LINES: {
			tx->fold_all_lines();
		} break;
		case EDIT_UNFOLD_ALL_LINES: {
			tx->unfold_all_lines();
		} break;
		default: {
			return false;
		}
	}
	return true;
}

void TextEditorBase::_load_theme_settings() {
	code_editor->get_text_editor()->get_syntax_highlighter()->update_cache();
}

void TextEditorBase::_validate_script() {
	emit_signal(CACHED_NAME("_validation_updated"));
}

void TextEditorBase::_saved_update() {
	if (was_unsaved != is_unsaved()) {
		was_unsaved = is_unsaved();
		emit_signal(CACHED_NAME("name_changed"));
	}
}

void TextEditorBase::_emit_request_save_new_history() {
	Dictionary state = get_navigation_state();
	state["ensure_caret_visible"] = true;
	previous_history_line = state["row"];
	emit_signal(CACHED_NAME("_request_save_new_history"), state);
}

void TextEditorBase::_emit_request_save_previous_state() {
	Dictionary state = get_navigation_state();
	state["ensure_caret_visible"] = true;
	previous_history_line = state["row"];
	emit_signal(CACHED_NAME("_request_save_previous_state"), state);
}

void TextEditorBase::add_syntax_highlighter(Ref<EditorSyntaxHighlighter> in_highlighter) {
	RETURN_IF(in_highlighter.is_null());

	highlighters.push_back(in_highlighter);
}

void TextEditorBase::set_syntax_highlighter(Ref<EditorSyntaxHighlighter> in_highlighter) {
	RETURN_IF(in_highlighter.is_null());

	CodeEdit *te = code_editor->get_text_editor();
	in_highlighter->_set_edited_resource(edited_res);
	te->set_syntax_highlighter(in_highlighter);
}

void TextEditorBase::set_edited_resource(const Ref<Resource> &in_res) {
	RETURN_IF(edited_res.is_valid());
	RETURN_IF(in_res.is_null());

	edited_res = in_res;

	Ref<TextFile> text_file = edited_res;
	String text;
	if (text_file.is_valid()) {
		text = text_file->get_text();
	}

	Ref<JSON> json_file = edited_res;
	if (json_file.is_valid()) {
		text = json_file->get_parsed_text();
	}

	code_editor->get_text_editor()->set_text(text);
	code_editor->get_text_editor()->clear_undo_history();
	code_editor->get_text_editor()->tag_saved_version();

	code_editor->update_line_and_column();
}

bool TextEditorBase::is_unsaved() {
	return code_editor->get_text_editor()->get_version() != code_editor->get_text_editor()->get_saved_version() || edited_res->get_path().is_empty(); // In memory.
}

void TextEditorBase::tag_saved_version() {
	code_editor->get_text_editor()->tag_saved_version();
	ScriptEditorBase::tag_saved_version();
	_saved_update();
}

void TextEditorBase::reload_text() {
	RETURN_IF(edited_res.is_null());

	CodeEdit *te = code_editor->get_text_editor();
	int column = te->get_caret_column();
	int row = te->get_caret_line();
	int h = te->get_h_scroll();
	int v = te->get_v_scroll();

	Ref<TextFile> text_file = edited_res;
	if (text_file.is_valid()) {
		te->set_text(text_file->get_text());
	}

	Ref<JSON> json_file = edited_res;
	if (json_file.is_valid()) {
		te->set_text(json_file->get_parsed_text());
	}

	Ref<Script> script = edited_res;
	if (script.is_valid()) {
		te->set_text(script->get_source_code());
	}

	Ref<ShaderInclude> shader_inc = edited_res;
	if (shader_inc.is_valid()) {
		te->set_text(shader_inc->get_code());
	}

	Ref<Shader> shader = edited_res;
	if (shader.is_valid()) {
		te->set_text(shader->get_code());
	}

	te->set_caret_line(row);
	te->set_caret_column(column);
	te->set_h_scroll(h);
	te->set_v_scroll(v);

	te->tag_saved_version();
	_saved_update();

	code_editor->update_line_and_column();
	if (editor_enabled) {
		_validate_script();
	}
}

void TextEditorBase::enable_editor() {
	if (editor_enabled) {
		return;
	}

	editor_enabled = true;

	_load_theme_settings();

	_validate_script();
}

void TextEditorBase::set_tooltip_request_func(const Callable &in_toolip_callback) {
	Variant args[1] = { this };
	const Variant *argp[] = { &args[0] };
	code_editor->get_text_editor()->set_tooltip_request_func(in_toolip_callback.bindp(argp, 1));
}

void TextEditorBase::set_edit_state(const Variant &in_state_arg, bool in_grab_focus) {
	code_editor->set_edit_state(in_state_arg);

	Dictionary state = in_state_arg;
	if (state.has("row")) {
		previous_history_line = state["row"];
	}
	if (state.has("syntax_highlighter")) {
		for (const Ref<EditorSyntaxHighlighter> &highlighter : highlighters) {
			if (highlighter->_get_name() == String(state["syntax_highlighter"])) {
				set_syntax_highlighter(highlighter);
				break;
			}
		}
	}

	if (in_grab_focus) {
		ensure_focus();
	}
}

TextEditorBase::TextEditorBase() {
	code_editor = heap_new(CodeTextEditor);
	code_editor->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	code_editor->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	code_editor->get_text_editor()->set_context_menu_enabled(false);
	code_editor->get_text_editor()->connect(SCENE_NAME(gui_input), member_callable(this, &TextEditorBase::_text_edit_gui_input));
	code_editor->get_text_editor()->connect(SCENE_NAME(text_changed), member_callable(this, &TextEditorBase::_saved_update));
	code_editor->connect("validate_script", member_callable(this, &TextEditorBase::_validate_script));
	code_editor->connect("load_theme_settings", member_callable(this, &TextEditorBase::_load_theme_settings));
	code_editor->connect("show_goto_popup", member_callable(this, &TextEditorBase::_edit_option).bind(SEARCH_GOTO_LINE));
	code_editor->connect("_request_save_new_history", member_callable(this, &TextEditorBase::_emit_request_save_new_history));

	context_menu = heap_new(PopupMenu);
	context_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &TextEditorBase::_edit_option));
	add_child(context_menu);

	goto_line_popup = heap_new(GotoLinePopup);
	add_child(goto_line_popup);

	Ref<EditorPlainTextSyntaxHighlighter> plain_highlighter;
	plain_highlighter.instantiate();
	add_syntax_highlighter(plain_highlighter);

	Ref<EditorStandardSyntaxHighlighter> highlighter;
	highlighter.instantiate();
	add_syntax_highlighter(highlighter);
	set_syntax_highlighter(plain_highlighter);

	update_settings();
}

TextEditorBase::~TextEditorBase() {
	highlighters.clear();
}

//// CodeEditorBase

void CodeEditorBase::EditMenusCEB::_update_breakpoint_list() {
	breakpoints_menu->clear();
	breakpoints_menu->reset_size();

	TextEditorBase *text_editor_base = _get_active_editor();
	if (text_editor_base == nullptr) {
		return;
	}

	PackedInt32Array breakpoint_list = text_editor_base->get_code_editor()->get_text_editor()->get_breakpointed_lines();
	if (breakpoint_list.is_empty()) {
		return;
	}

	breakpoints_menu->add_separator();

	for (int i = 0; i < breakpoint_list.size(); i++) {
		// Strip edges to remove spaces or tabs.
		// Also replace any tabs by spaces, since we can't print tabs in the menu.
		String line = text_editor_base->get_code_editor()->get_text_editor()->get_line(breakpoint_list[i]).replace("\t", "  ").strip_edges();

		// Limit the size of the line if too big.
		if (line.length() > 50) {
			line = line.substr(0, 50);
		}

		breakpoints_menu->add_item(String::num_int64(breakpoint_list[i] + 1) + " - `" + line + "`");
		breakpoints_menu->set_item_metadata(-1, breakpoint_list[i]);
	}
}

void CodeEditorBase::EditMenusCEB::_breakpoint_item_pressed(int in_idx_arg) {
	TextEditorBase *text_editor_base = _get_active_editor();
	RETURN_IF_NULL(text_editor_base);
	if (in_idx_arg < 4) { // Any item before the separator.
		_edit_option(breakpoints_menu->get_item_id(in_idx_arg));
	} else {
		text_editor_base->goto_line_centered(breakpoints_menu->get_item_metadata(in_idx_arg));
	}
}

void CodeEditorBase::EditMenusCEB::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_POSTINITIALIZE: {
			// Update immediately for shortcuts.
			_update_breakpoint_list();
		}
	}
}

CodeEditorBase::EditMenusCEB::EditMenusCEB(DocumentEditorContainer *in_document_editor_container, String in_breakpoint_menu_name) : EditMenus(in_document_editor_container) {
	edit_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("ui_text_completion_query"), EDIT_COMPLETE);
	_popup_move_item(EDIT_TRIM_TRAILING_WHITESAPCE, edit_menu->get_popup(), false);
	edit_menu_line->add_shortcut(ED_GET_SHORTCUT("script_text_editor/toggle_comment"), EDIT_TOGGLE_COMMENT);

	breakpoints_menu = heap_new(PopupMenu);
	goto_menu->get_popup()->add_submenu_entity_item(TTRC(in_breakpoint_menu_name), breakpoints_menu);
	breakpoints_menu->connect("about_to_popup", member_callable(this, &EditMenusCEB::_update_breakpoint_list));
	breakpoints_menu->connect("index_pressed", member_callable(this, &EditMenusCEB::_breakpoint_item_pressed));
}

void CodeEditorBase::set_breakpoint(int in_line, bool in_enabled) {
	code_editor->get_text_editor()->set_line_as_breakpoint(in_line, in_enabled);
}

void CodeEditorBase::_show_warnings_panel(bool in_show) {
	warnings_panel->set_visible(in_show);
}

bool CodeEditorBase::_warning_clicked(const Variant &in_line) {
	if (in_line.get_type() == Variant::INT) {
		goto_line_centered(in_line.operator int64_t());
		return true;
	}
	return false;
}

void CodeEditorBase::_make_context_menu(bool in_selection, bool in_foldable, const Vector2 &in_position, bool in_show) {
	TextEditorBase::_make_context_menu(in_selection, in_foldable, in_position, false);
	context_menu->add_shortcut(ED_GET_SHORTCUT("script_text_editor/toggle_comment"), EDIT_TOGGLE_COMMENT);
	_popup_move_item(EDIT_UNINDENT, context_menu);

	if (in_show) {
		_show_context_menu(in_position);
	}
}

void CodeEditorBase::_code_complete_scripts(void *in_ud, const String &in_code_arg, List<EditorLanguage::CompletionOption> *out_options, bool &out_force) {
	CodeEditorBase *ste = (CodeEditorBase *)in_ud;
	ste->_code_complete_script(in_code_arg, out_options, out_force);
}

bool CodeEditorBase::_edit_option(int in_option) {
	CodeEdit *tx = code_editor->get_text_editor();
	tx->apply_ime();

	switch (in_option) {
		case DEBUG_TOGGLE_BREAKPOINT:
		case DEBUG_REMOVE_ALL_BREAKPOINTS:
		case DEBUG_GOTO_NEXT_BREAKPOINT:
		case DEBUG_GOTO_PREV_BREAKPOINT: {
			member_callable((Control *)tx, &Control::grab_focus).call_deferred(false);
		}
	}

	switch (in_option) {
		case DEBUG_TOGGLE_BREAKPOINT: {
			Vector<int> sorted_carets = tx->get_sorted_carets();
			int last_line = -1;

			for (const int &c : sorted_carets) {
				int from = tx->get_selection_from_line(c);
				from += from == last_line ? 1 : 0;

				int to = tx->get_selection_to_line(c);
				if (to < from) {
					continue;
				}

				// Check first if there's any lines with breakpoints in the selection.
				bool selection_has_breakpoints = false;
				for (int line = from; line <= to; line++) {
					if (tx->is_line_breakpointed(line)) {
						selection_has_breakpoints = true;
						break;
					}
				}

				// Set breakpoint on caret or remove all bookmarks from the selection.
				if (!selection_has_breakpoints) {
					if (tx->get_caret_line(c) != last_line) {
						tx->set_line_as_breakpoint(tx->get_caret_line(c), true);
					}
				} else {
					for (int line = from; line <= to; line++) {
						tx->set_line_as_breakpoint(line, false);
					}
				}

				last_line = to;
			}
		} break;
		case DEBUG_GOTO_NEXT_BREAKPOINT: {
			PackedInt32Array bpoints = tx->get_breakpointed_lines();
			if (bpoints.is_empty()) {
				return true;
			}

			int current_line = tx->get_caret_line();
			int bpoint_idx = 0;
			if (current_line < (int)bpoints[bpoints.size() - 1]) {
				while (bpoint_idx < bpoints.size() && bpoints[bpoint_idx] <= current_line) {
					bpoint_idx++;
				}
			}
			ScriptEditorNavigationMarker::get_singleton()->locate_begin();
			goto_line_centered(bpoints[bpoint_idx]);
			ScriptEditorNavigationMarker::get_singleton()->locate_end();
		} break;
		case DEBUG_GOTO_PREV_BREAKPOINT: {
			PackedInt32Array bpoints = tx->get_breakpointed_lines();
			if (bpoints.is_empty()) {
				return true;
			}

			int current_line = tx->get_caret_line();
			int bpoint_idx = bpoints.size() - 1;
			if (current_line > (int)bpoints[0]) {
				while (bpoint_idx >= 0 && bpoints[bpoint_idx] >= current_line) {
					bpoint_idx--;
				}
			}
			ScriptEditorNavigationMarker::get_singleton()->locate_begin();
			goto_line_centered(bpoints[bpoint_idx]);
			ScriptEditorNavigationMarker::get_singleton()->locate_end();
		} break;
		case DEBUG_REMOVE_ALL_BREAKPOINTS: {
			for (int line : tx->get_breakpointed_lines()) {
				tx->set_line_as_breakpoint(line, false);
			}
		} break;
		default: {
			return TextEditorBase::_edit_option(in_option);
		}
	}
	return true;
}

CodeEditorBase::CodeEditorBase() {
	code_editor->set_code_complete_func(_code_complete_scripts, this);
	code_editor->connect("show_warnings_panel", member_callable(this, &CodeEditorBase::_show_warnings_panel));
	code_editor->get_text_editor()->set_symbol_lookup_on_click_enabled(true);
	code_editor->get_text_editor()->connect("breakpoint_toggled", member_callable(this, &CodeEditorBase::_breakpoint_toggled));

	warnings_panel = heap_new(RichTextLabel);
	warnings_panel->set_custom_minimum_size(Size2(0, 100 * EDSCALE));
	warnings_panel->set_h_size_flags(SIZE_EXPAND_FILL);
	warnings_panel->set_meta_underline(true);
	warnings_panel->set_selection_enabled(true);
	warnings_panel->set_context_menu_enabled(true);
	warnings_panel->set_focus_mode(FOCUS_CLICK);
	warnings_panel->hide();
	warnings_panel->connect("meta_clicked", member_callable(this, &CodeEditorBase::_warning_clicked));

	editor_box = heap_new(VSplitContainer);
	add_child(editor_box);
	editor_box->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	editor_box->set_v_size_flags(SIZE_EXPAND_FILL);
}

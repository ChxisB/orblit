/**************************************************************************/
/*  text_editor_base_menus.cpp                                            */

#include "core/object/callable_mp.h"
#include "editor/script/script_editor_base.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/script/syntax_highlighters.h"
#include "editor/script/text_editor_rules.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/menu_button.h"
#include "systems/display/display_system.h"

namespace {

// One row of a command menu. A row without a shortcut is a separator.
struct TextMenuRow {
	const char *shortcut = nullptr;
	int option = 0;
};

template <int N>
void add_text_menu_rows(PopupMenu *io_menu, const TextMenuRow (&in_rows)[N]) {
	for (const TextMenuRow &row : in_rows) {
		if (row.shortcut) {
			io_menu->add_shortcut(ED_GET_SHORTCUT(row.shortcut), row.option);
		} else {
			io_menu->add_separator();
		}
	}
}

template <int N>
PopupMenu *add_text_submenu(PopupMenu *io_parent, const char *in_title, const Callable &in_pressed, const TextMenuRow (&in_rows)[N]) {
	PopupMenu *submenu = heap_new(PopupMenu);
	add_text_menu_rows(submenu, in_rows);
	submenu->connect(SCENE_NAME(id_pressed), in_pressed);
	io_parent->add_submenu_entity_item(in_title, submenu);
	return submenu;
}

MenuButton *make_text_bar_menu(const char *in_title) {
	MenuButton *button = heap_new(MenuButton);
	button->set_text(in_title);
	button->set_theme_type_variation("FlatMenuButton");
	button->set_flat(false);
	button->set_switch_on_hover(true);
	return button;
}

} // namespace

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

TextEditorBase::EditMenus::EditMenus(DocumentEditorContainer *in_document_editor_container) {
	document_editor_container = in_document_editor_container;

	edit_menu = make_text_bar_menu(TTRC("Edit"));
	add_child(edit_menu);
	edit_menu->connect("about_to_popup", member_callable(this, &EditMenus::_prepare_edit_menu));
	_build_edit_menu();

	search_menu = make_text_bar_menu(TTRC("Search"));
	add_child(search_menu);
	_build_search_menu();

	goto_menu = make_text_bar_menu(TTRC("Go To"));
	add_child(goto_menu);
	_build_goto_menu();
}

void TextEditorBase::EditMenus::_build_edit_menu() {
	static const TextMenuRow text_rows[] = {
		{ "ui_undo", EDIT_UNDO },
		{ "ui_redo", EDIT_REDO },
		{},
		{ "ui_cut", EDIT_CUT },
		{ "ui_copy", EDIT_COPY },
		{ "ui_paste", EDIT_PASTE },
		{},
		{ "ui_text_select_all", EDIT_SELECT_ALL },
		{ "script_text_editor/duplicate_selection", EDIT_DUPLICATE_SELECTION },
		{ "script_text_editor/duplicate_lines", EDIT_DUPLICATE_LINES },
		{ "script_text_editor/toggle_word_wrap", EDIT_TOGGLE_WORD_WRAP },
		{},
		{ "script_text_editor/insert_snippet", EDIT_INSERT_SNIPPET },
		{ "script_text_editor/save_snippet", EDIT_SAVE_SNIPPET },
		{},
	};
	static const TextMenuRow line_rows[] = {
		{ "script_text_editor/move_up", EDIT_MOVE_LINE_UP },
		{ "script_text_editor/move_down", EDIT_MOVE_LINE_DOWN },
		{ "script_text_editor/indent", EDIT_INDENT },
		{ "script_text_editor/unindent", EDIT_UNINDENT },
		{ "script_text_editor/delete_line", EDIT_DELETE_LINE },
		{ "script_text_editor/join_lines", EDIT_JOIN_LINES },
	};
	static const TextMenuRow fold_rows[] = {
		{ "script_text_editor/toggle_fold_line", EDIT_TOGGLE_FOLD_LINE },
		{ "script_text_editor/fold_all_lines", EDIT_FOLD_ALL_LINES },
		{ "script_text_editor/unfold_all_lines", EDIT_UNFOLD_ALL_LINES },
	};
	static const TextMenuRow trim_rows[] = {
		{ "script_text_editor/trim_trailing_whitespace", EDIT_TRIM_TRAILING_WHITESAPCE },
		{ "script_text_editor/trim_final_newlines", EDIT_TRIM_FINAL_NEWLINES },
	};
	static const TextMenuRow indent_rows[] = {
		{ "script_text_editor/convert_indent_to_spaces", EDIT_CONVERT_INDENT_TO_SPACES },
		{ "script_text_editor/convert_indent_to_tabs", EDIT_CONVERT_INDENT_TO_TABS },
	};
	static const TextMenuRow case_rows[] = {
		{ "script_text_editor/convert_to_uppercase", EDIT_TO_UPPERCASE },
		{ "script_text_editor/convert_to_lowercase", EDIT_TO_LOWERCASE },
		{ "script_text_editor/capitalize", EDIT_CAPITALIZE },
	};

	PopupMenu *popup = edit_menu->get_popup();
	const Callable pressed = member_callable(this, &EditMenus::_edit_option);

	add_text_menu_rows(popup, text_rows);
	edit_menu_line = add_text_submenu(popup, TTRC("Line"), pressed, line_rows);
	edit_menu_fold = add_text_submenu(popup, TTRC("Folding"), pressed, fold_rows);
	popup->add_separator();
	add_text_menu_rows(popup, trim_rows);
	edit_menu_convert_indent = add_text_submenu(popup, TTRC("Indentation"), pressed, indent_rows);
	popup->connect(SCENE_NAME(id_pressed), pressed);
	popup->add_separator();
	edit_menu_convert = add_text_submenu(popup, TTRC("Convert Case"), pressed, case_rows);

	highlighter_menu = heap_new(PopupMenu);
	popup->add_submenu_entity_item(TTRC("Syntax Highlighter"), highlighter_menu);
	highlighter_menu->connect("about_to_popup", member_callable(this, &EditMenus::_update_highlighter_menu));
	highlighter_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &EditMenus::_change_syntax_highlighter));
}

void TextEditorBase::EditMenus::_build_search_menu() {
	static const TextMenuRow rows[] = {
		{ "script_text_editor/find", SEARCH_FIND },
		{ "script_text_editor/find_next", SEARCH_FIND_NEXT },
		{ "script_text_editor/find_previous", SEARCH_FIND_PREV },
		{ "script_text_editor/replace", SEARCH_REPLACE },
		{},
		{ "editor/find_in_files", SEARCH_IN_FILES },
		{ "editor/replace_in_files", REPLACE_IN_FILES },
	};
	add_text_menu_rows(search_menu->get_popup(), rows);
	search_menu->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &EditMenus::_edit_option));
}

void TextEditorBase::EditMenus::_build_goto_menu() {
	static const TextMenuRow rows[] = {
		{ "script_text_editor/goto_line", SEARCH_GOTO_LINE },
		{},
	};
	PopupMenu *popup = goto_menu->get_popup();
	add_text_menu_rows(popup, rows);

	bookmarks_menu = heap_new(PopupMenu);
	popup->add_submenu_entity_item(TTRC("Bookmarks"), bookmarks_menu);
	bookmarks_menu->connect("about_to_popup", member_callable(this, &EditMenus::_update_bookmark_list));
	bookmarks_menu->connect("index_pressed", member_callable(this, &EditMenus::_bookmark_item_pressed));
	popup->connect(SCENE_NAME(id_pressed), member_callable(this, &EditMenus::_edit_option));

	// Filled now so that its shortcuts work before it is first opened.
	_update_bookmark_list();
}

void TextEditorBase::EditMenus::_prepare_edit_menu() {
	TextEditorBase *script_text_editor = _get_active_editor();
	RETURN_IF_NULL(script_text_editor);
	const CodeEdit *text = script_text_editor->code_editor->get_text_editor();
	PopupMenu *popup = edit_menu->get_popup();
	popup->set_item_disabled(popup->get_item_index(EDIT_UNDO), !text->has_undo());
	popup->set_item_disabled(popup->get_item_index(EDIT_REDO), !text->has_redo());
}

void TextEditorBase::EditMenus::_update_highlighter_menu() {
	TextEditorBase *script_text_editor = _get_active_editor();
	RETURN_IF_NULL(script_text_editor);

	const Ref<EditorSyntaxHighlighter> in_use = script_text_editor->get_code_editor()->get_text_editor()->get_syntax_highlighter();
	highlighter_menu->clear();
	for (const Ref<EditorSyntaxHighlighter> &offered : script_text_editor->highlighters) {
		highlighter_menu->add_radio_check_item(offered->_get_name());
		highlighter_menu->set_item_checked(-1, offered == in_use);
	}
}

void TextEditorBase::EditMenus::_change_syntax_highlighter(int in_idx_arg) {
	TextEditorBase *script_text_editor = _get_active_editor();
	RETURN_IF_NULL(script_text_editor);
	RETURN_IF_BAD_INDEX(in_idx_arg, (int)script_text_editor->highlighters.size());
	script_text_editor->set_syntax_highlighter(script_text_editor->highlighters[in_idx_arg]);
}

void TextEditorBase::EditMenus::_add_line_rows(PopupMenu *io_menu, const CodeEdit *in_text, const PackedInt32Array &in_lines) {
	if (in_lines.is_empty()) {
		return;
	}
	io_menu->add_separator();
	for (const int32_t line : in_lines) {
		const String preview = TextEditorRules::menu_line_preview(in_text->get_line(line));
		io_menu->add_item(String::num_int64(line + 1) + " - `" + preview + "`");
		io_menu->set_item_metadata(-1, line);
	}
}

void TextEditorBase::EditMenus::_update_bookmark_list() {
	// As many rows as LINE_MENU_COMMAND_COUNT, which is how a press tells them from bookmarks.
	static const TextMenuRow commands[] = {
		{ "script_text_editor/toggle_bookmark", BOOKMARK_TOGGLE },
		{ "script_text_editor/remove_all_bookmarks", BOOKMARK_REMOVE_ALL },
		{ "script_text_editor/goto_next_bookmark", BOOKMARK_GOTO_NEXT },
		{ "script_text_editor/goto_previous_bookmark", BOOKMARK_GOTO_PREV },
	};
	bookmarks_menu->clear();
	bookmarks_menu->reset_size();
	add_text_menu_rows(bookmarks_menu, commands);

	TextEditorBase *active = _get_active_editor();
	if (active == nullptr) {
		return;
	}
	const CodeEdit *text = active->code_editor->get_text_editor();
	_add_line_rows(bookmarks_menu, text, text->get_bookmarked_lines());
}

void TextEditorBase::EditMenus::_bookmark_item_pressed(int in_idx_arg) {
	TextEditorBase *script_text_editor = _get_active_editor();
	RETURN_IF_NULL(script_text_editor);
	if (in_idx_arg < TextEditorRules::LINE_MENU_COMMAND_COUNT) {
		script_text_editor->_edit_option(bookmarks_menu->get_item_id(in_idx_arg));
	} else {
		script_text_editor->_jump_to_line(bookmarks_menu->get_item_metadata(in_idx_arg));
	}
}

void TextEditorBase::_make_context_menu(bool in_selection, bool in_foldable, const Vector2 &in_position, bool in_show) {
	static const TextMenuRow text_rows[] = {
		{ "ui_undo", EDIT_UNDO },
		{ "ui_redo", EDIT_REDO },
		{},
		{ "ui_cut", EDIT_CUT },
		{ "ui_copy", EDIT_COPY },
		{ "ui_paste", EDIT_PASTE },
		{},
		{ "ui_text_select_all", EDIT_SELECT_ALL },
		{},
		{ "script_text_editor/indent", EDIT_INDENT },
		{ "script_text_editor/unindent", EDIT_UNINDENT },
		{ "script_text_editor/toggle_bookmark", BOOKMARK_TOGGLE },
	};
	static const TextMenuRow selection_rows[] = {
		{},
		{ "script_text_editor/convert_to_uppercase", EDIT_TO_UPPERCASE },
		{ "script_text_editor/convert_to_lowercase", EDIT_TO_LOWERCASE },
	};

	context_menu->clear();
	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_EMOJI_AND_SYMBOL_PICKER)) {
		context_menu->add_item(TTRC("Emoji & Symbols"), EDIT_EMOJI_AND_SYMBOL);
		context_menu->add_separator();
	}
	add_text_menu_rows(context_menu, text_rows);
	if (in_selection) {
		add_text_menu_rows(context_menu, selection_rows);
	}
	if (in_foldable) {
		context_menu->add_shortcut(ED_GET_SHORTCUT("script_text_editor/toggle_fold_line"), EDIT_TOGGLE_FOLD_LINE);
	}

	// A subclass passes false to add its own rows first.
	if (in_show) {
		_show_context_menu(in_position);
	}
}

void TextEditorBase::_show_context_menu(const Vector2 &in_position) {
	const CodeEdit *text = code_editor->get_text_editor();
	context_menu->set_item_disabled(context_menu->get_item_index(EDIT_UNDO), !text->has_undo());
	context_menu->set_item_disabled(context_menu->get_item_index(EDIT_REDO), !text->has_redo());

	context_menu->set_position(get_screen_position() + in_position);
	context_menu->reset_size();
	context_menu->popup();
}

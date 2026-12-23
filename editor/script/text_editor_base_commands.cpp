/**************************************************************************/
/*  text_editor_base_commands.cpp                                         */

#include "editor/script/find_in_files.h"
#include "editor/script/script_editor_base.h"
#include "editor/widgets/code_snippet_tool.h"

bool TextEditorBase::_edit_option(int in_op) {
	struct TextCommand {
		int option;
		// False when the command opens a bar or a dialog, which takes the focus itself.
		bool focuses_text;
		void (*run)(TextEditorBase &, CodeEdit &);
	};
	static const TextCommand commands[] = {
		{ EDIT_UNDO, true, [](TextEditorBase &, CodeEdit &text) { text.undo(); } },
		{ EDIT_REDO, true, [](TextEditorBase &, CodeEdit &text) { text.redo(); } },
		{ EDIT_CUT, true, [](TextEditorBase &, CodeEdit &text) { text.cut(); } },
		{ EDIT_COPY, true, [](TextEditorBase &, CodeEdit &text) { text.copy(); } },
		{ EDIT_PASTE, true, [](TextEditorBase &, CodeEdit &text) { text.paste(); } },
		{ EDIT_SELECT_ALL, true, [](TextEditorBase &, CodeEdit &text) { text.select_all(); } },
		{ EDIT_EMOJI_AND_SYMBOL, true, [](TextEditorBase &, CodeEdit &text) { text.show_emoji_and_symbol_picker(); } },

		{ EDIT_MOVE_LINE_UP, true, [](TextEditorBase &, CodeEdit &text) { text.move_lines_up(); } },
		{ EDIT_MOVE_LINE_DOWN, true, [](TextEditorBase &, CodeEdit &text) { text.move_lines_down(); } },
		{ EDIT_DELETE_LINE, true, [](TextEditorBase &, CodeEdit &text) { text.delete_lines(); } },
		{ EDIT_JOIN_LINES, true, [](TextEditorBase &, CodeEdit &text) { text.join_lines(); } },
		{ EDIT_DUPLICATE_SELECTION, true, [](TextEditorBase &, CodeEdit &text) { text.duplicate_selection(); } },
		{ EDIT_DUPLICATE_LINES, true, [](TextEditorBase &, CodeEdit &text) { text.duplicate_lines(); } },

		{ EDIT_INDENT, true, [](TextEditorBase &, CodeEdit &text) { text.indent_lines(); } },
		{ EDIT_UNINDENT, true, [](TextEditorBase &, CodeEdit &text) { text.unindent_lines(); } },
		{ EDIT_CONVERT_INDENT_TO_SPACES, true, [](TextEditorBase &self, CodeEdit &) {
			 self.code_editor->set_indent_using_spaces(true);
			 self.convert_indent();
		 } },
		{ EDIT_CONVERT_INDENT_TO_TABS, true, [](TextEditorBase &self, CodeEdit &) {
			 self.code_editor->set_indent_using_spaces(false);
			 self.convert_indent();
		 } },
		{ EDIT_TRIM_TRAILING_WHITESAPCE, true, [](TextEditorBase &self, CodeEdit &) { self.trim_trailing_whitespace(); } },
		{ EDIT_TRIM_FINAL_NEWLINES, true, [](TextEditorBase &self, CodeEdit &) { self.trim_final_newlines(); } },

		{ EDIT_TO_UPPERCASE, true, [](TextEditorBase &self, CodeEdit &) { self._convert_case(CodeTextEditor::UPPER); } },
		{ EDIT_TO_LOWERCASE, true, [](TextEditorBase &self, CodeEdit &) { self._convert_case(CodeTextEditor::LOWER); } },
		{ EDIT_CAPITALIZE, true, [](TextEditorBase &self, CodeEdit &) { self._convert_case(CodeTextEditor::CAPITALIZE); } },

		{ EDIT_TOGGLE_FOLD_LINE, true, [](TextEditorBase &, CodeEdit &text) { text.toggle_foldable_lines_at_carets(); } },
		{ EDIT_FOLD_ALL_LINES, true, [](TextEditorBase &, CodeEdit &text) { text.fold_all_lines(); } },
		{ EDIT_UNFOLD_ALL_LINES, true, [](TextEditorBase &, CodeEdit &text) { text.unfold_all_lines(); } },
		{ EDIT_TOGGLE_WORD_WRAP, true, [](TextEditorBase &, CodeEdit &text) {
			 const bool wraps = text.get_line_wrapping_mode() == TextEdit::LINE_WRAPPING_BOUNDARY;
			 text.set_line_wrapping_mode(wraps ? TextEdit::LINE_WRAPPING_NONE : TextEdit::LINE_WRAPPING_BOUNDARY);
		 } },

		{ EDIT_INSERT_SNIPPET, true, [](TextEditorBase &self, CodeEdit &) { self.code_editor->get_snippet_tool()->show_menu(); } },
		{ EDIT_SAVE_SNIPPET, false, [](TextEditorBase &self, CodeEdit &) { self.code_editor->get_snippet_tool()->ask_name(); } },

		{ SEARCH_FIND, false, [](TextEditorBase &self, CodeEdit &) { self.code_editor->get_find_replace_bar()->popup_search(); } },
		{ SEARCH_FIND_NEXT, true, [](TextEditorBase &self, CodeEdit &) { self.code_editor->get_find_replace_bar()->search_next(); } },
		{ SEARCH_FIND_PREV, true, [](TextEditorBase &self, CodeEdit &) { self.code_editor->get_find_replace_bar()->search_prev(); } },
		{ SEARCH_REPLACE, false, [](TextEditorBase &self, CodeEdit &) { self.code_editor->get_find_replace_bar()->popup_replace(); } },
		{ SEARCH_IN_FILES, false, [](TextEditorBase &, CodeEdit &text) { FindInFiles::get_singleton()->open_dock(text.get_selected_text(), false); } },
		{ REPLACE_IN_FILES, false, [](TextEditorBase &, CodeEdit &text) { FindInFiles::get_singleton()->open_dock(text.get_selected_text(), true); } },
		{ SEARCH_GOTO_LINE, false, [](TextEditorBase &self, CodeEdit &) { self.goto_line_popup->popup_find_line(self.code_editor); } },

		{ BOOKMARK_TOGGLE, true, [](TextEditorBase &self, CodeEdit &) { self.code_editor->toggle_bookmark(); } },
		{ BOOKMARK_GOTO_NEXT, true, [](TextEditorBase &self, CodeEdit &) { self._jump_to_bookmark(true); } },
		{ BOOKMARK_GOTO_PREV, true, [](TextEditorBase &self, CodeEdit &) { self._jump_to_bookmark(false); } },
		{ BOOKMARK_REMOVE_ALL, true, [](TextEditorBase &self, CodeEdit &) { self.code_editor->remove_all_bookmarks(); } },
	};

	CodeEdit *text = code_editor->get_text_editor();
	text->apply_ime();
	for (const TextCommand &command : commands) {
		if (command.option != in_op) {
			continue;
		}
		if (command.focuses_text) {
			_focus_text_deferred();
		}
		command.run(*this, *text);
		return true;
	}
	return false;
}

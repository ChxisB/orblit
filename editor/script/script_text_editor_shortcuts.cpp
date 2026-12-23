/**************************************************************************/
/*  script_text_editor_shortcuts.cpp                                      */

#include "core/os/keyboard.h"
#include "editor/script/script_text_editor.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"

namespace ScriptShortcutTable {

struct Row {
	const char *path;
	const char *label;
	Key key;
	// A key for macOS only. None means that the default key is used there too.
	Key macos_key;
	bool physical;
	bool also_command;
};

constexpr Key NO_KEY = Key::NONE;

template <size_t COUNT>
void register_rows(const Row (&in_rows)[COUNT]) {
	for (const Row &row : in_rows) {
		if (row.also_command) {
			ED_SHORTCUT_AND_COMMAND(row.path, row.label, row.key);
		} else {
			ED_SHORTCUT(row.path, row.label, row.key, row.physical);
		}
		if (row.macos_key != NO_KEY) {
			ED_SHORTCUT_OVERRIDE(row.path, "macos", row.macos_key);
		}
	}
}

} // namespace ScriptShortcutTable

void ScriptTextEditor::register_editor() {
	using ScriptShortcutTable::NO_KEY;
	using ScriptShortcutTable::Row;
	constexpr KeyModifierMask CMD = KeyModifierMask::CMD_OR_CTRL;

	// Indent has no key of its own, because Tab does the same for a whole selection.
	static const Row editing_rows[] = {
		{ "script_text_editor/move_up", TTRC("Move Up"), KeyModifierMask::ALT | Key::UP, NO_KEY, false, false },
		{ "script_text_editor/move_down", TTRC("Move Down"), KeyModifierMask::ALT | Key::DOWN, NO_KEY, false, false },
		{ "script_text_editor/delete_line", TTRC("Delete Line"), CMD | KeyModifierMask::SHIFT | Key::K, NO_KEY, false, false },
		{ "script_text_editor/join_lines", TTRC("Join Lines"), CMD | KeyModifierMask::SHIFT | Key::J, NO_KEY, false, false },
		{ "script_text_editor/indent", TTRC("Indent"), Key::NONE, NO_KEY, false, false },
		{ "script_text_editor/unindent", TTRC("Unindent"), KeyModifierMask::SHIFT | Key::TAB, NO_KEY, false, false },
	};
	ScriptShortcutTable::register_rows(editing_rows);

	ED_SHORTCUT_ARRAY("script_text_editor/toggle_comment", TTRC("Toggle Comment"), { int32_t(CMD | Key::K), int32_t(CMD | Key::SLASH), int32_t(CMD | Key::KP_DIVIDE), int32_t(CMD | Key::NUMBERSIGN) });

	static const Row text_rows[] = {
		{ "script_text_editor/toggle_fold_line", TTRC("Fold/Unfold Line"), KeyModifierMask::ALT | Key::F, KeyModifierMask::CTRL | KeyModifierMask::META | Key::F, false, false },
		{ "script_text_editor/fold_all_lines", TTRC("Fold All Lines"), Key::NONE, NO_KEY, false, false },
		{ "script_text_editor/create_code_region", TTRC("Create Code Region"), KeyModifierMask::ALT | Key::R, NO_KEY, false, false },
		{ "script_text_editor/unfold_all_lines", TTRC("Unfold All Lines"), Key::NONE, NO_KEY, false, false },
		{ "script_text_editor/duplicate_selection", TTRC("Duplicate Selection"), KeyModifierMask::SHIFT | KeyModifierMask::CTRL | Key::D, KeyModifierMask::SHIFT | KeyModifierMask::META | Key::C, false, false },
		{ "script_text_editor/duplicate_lines", TTRC("Duplicate Lines"), CMD | KeyModifierMask::ALT | Key::DOWN, CMD | KeyModifierMask::SHIFT | Key::DOWN, false, false },
		{ "script_text_editor/insert_snippet", TTRC("Insert Snippet..."), CMD | Key::E, NO_KEY, false, false },
		{ "script_text_editor/save_snippet", TTRC("Save Selection as Snippet..."), Key::NONE, NO_KEY, false, false },
		{ "script_text_editor/evaluate_selection", TTRC("Evaluate Selection"), CMD | KeyModifierMask::SHIFT | Key::E, NO_KEY, false, false },
		{ "script_text_editor/toggle_word_wrap", TTRC("Toggle Word Wrap"), KeyModifierMask::ALT | Key::Z, NO_KEY, false, false },
		{ "script_text_editor/trim_trailing_whitespace", TTRC("Trim Trailing Whitespace"), CMD | KeyModifierMask::ALT | Key::T, NO_KEY, false, false },
		{ "script_text_editor/trim_final_newlines", TTRC("Trim Final Newlines"), Key::NONE, NO_KEY, false, false },
		{ "script_text_editor/convert_indent_to_spaces", TTRC("Convert Indent to Spaces"), CMD | KeyModifierMask::SHIFT | Key::Y, NO_KEY, false, false },
		{ "script_text_editor/convert_indent_to_tabs", TTRC("Convert Indent to Tabs"), CMD | KeyModifierMask::SHIFT | Key::I, NO_KEY, false, false },
		{ "script_text_editor/auto_indent", TTRC("Auto Indent"), CMD | Key::I, NO_KEY, false, false },
	};
	ScriptShortcutTable::register_rows(text_rows);

	static const Row search_rows[] = {
		{ "script_text_editor/find", TTRC("Find..."), CMD | Key::F, NO_KEY, false, true },
		{ "script_text_editor/find_next", TTRC("Find Next"), Key::F3, KeyModifierMask::META | Key::G, false, false },
		{ "script_text_editor/find_previous", TTRC("Find Previous"), KeyModifierMask::SHIFT | Key::F3, KeyModifierMask::META | KeyModifierMask::SHIFT | Key::G, false, false },
		{ "script_text_editor/replace", TTRC("Replace..."), KeyModifierMask::CTRL | Key::R, KeyModifierMask::ALT | KeyModifierMask::META | Key::F, false, true },
		{ "script_text_editor/show_tooltip", TTRC("Show Tooltip"), KeyModifierMask::ALT | Key::SLASH, NO_KEY, true, false },
		{ "script_text_editor/contextual_help", TTRC("Contextual Help"), KeyModifierMask::ALT | Key::F1, KeyModifierMask::ALT | KeyModifierMask::SHIFT | Key::SPACE, false, false },
	};
	ScriptShortcutTable::register_rows(search_rows);

	static const Row navigation_rows[] = {
		{ "script_text_editor/toggle_bookmark", TTRC("Toggle Bookmark"), CMD | KeyModifierMask::ALT | Key::B, NO_KEY, false, false },
		{ "script_text_editor/goto_next_bookmark", TTRC("Go to Next Bookmark"), CMD | Key::B, CMD | KeyModifierMask::SHIFT | KeyModifierMask::ALT | Key::B, false, false },
		{ "script_text_editor/goto_previous_bookmark", TTRC("Go to Previous Bookmark"), CMD | KeyModifierMask::SHIFT | Key::B, NO_KEY, false, false },
		{ "script_text_editor/remove_all_bookmarks", TTRC("Remove All Bookmarks"), Key::NONE, NO_KEY, false, false },
		{ "script_text_editor/goto_function", TTRC("Go to Function..."), KeyModifierMask::ALT | KeyModifierMask::CTRL | Key::F, KeyModifierMask::CTRL | KeyModifierMask::META | Key::J, false, false },
		{ "script_text_editor/goto_line", TTRC("Go to Line..."), CMD | Key::G, CMD | Key::L, false, false },
		{ "script_text_editor/goto_symbol", TTRC("Lookup Symbol"), Key::NONE, NO_KEY, false, false },
		{ "script_text_editor/rename_symbol", TTRC("Rename Symbol"), Key::F2, NO_KEY, false, false },
		{ "script_text_editor/toggle_breakpoint", TTRC("Toggle Breakpoint"), Key::F9, KeyModifierMask::META | KeyModifierMask::SHIFT | Key::B, false, false },
		{ "script_text_editor/remove_all_breakpoints", TTRC("Remove All Breakpoints"), CMD | KeyModifierMask::SHIFT | Key::F9, NO_KEY, false, false },
		// Control is used on macOS too, because Command and Comma open the editor settings there.
		{ "script_text_editor/goto_next_breakpoint", TTRC("Go to Next Breakpoint"), KeyModifierMask::CTRL | Key::PERIOD, NO_KEY, false, false },
		{ "script_text_editor/goto_previous_breakpoint", TTRC("Go to Previous Breakpoint"), KeyModifierMask::CTRL | Key::COMMA, NO_KEY, false, false },
	};
	ScriptShortcutTable::register_rows(navigation_rows);

	ScriptEditor::register_create_script_editor_function(create_editor);
}

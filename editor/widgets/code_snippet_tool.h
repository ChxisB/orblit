/**************************************************************************/
/*  code_snippet_tool.h                                                   */

#pragma once

#include "core/containers/vector.h"
#include "editor/widgets/code_snippets.h"
#include "scene/stage/entity.h"

class CodeEdit;
class ConfirmationDialog;
class InputEventKey;
class LineEdit;
class PopupMenu;

// Puts snippets in a code area. It expands the name typed before the caret, lists the
// snippets in a menu, walks the holes of the snippet it just placed, and saves a selection
// to the project file. The editor of a language gives its group, such as shader.
class CodeSnippetTool : public Entity {
	ORBLIT_CLASS(CodeSnippetTool, Entity);

	struct Hole {
		int line = 0;
		int column = 0;
		int length = 0;
	};

	CodeEdit *edit = nullptr;
	String group;

	// The holes of the snippet placed last. It is empty when no walk is on.
	Vector<Hole> holes;
	int current = -1;
	Point2i end;
	int line_count = 0;
	int line_length = 0;

	Vector<CodeSnippet> listed;
	PopupMenu *menu = nullptr;
	ConfirmationDialog *name_dialog = nullptr;
	LineEdit *name_edit = nullptr;
	String pending_body;

	String _read_file() const;
	String _get_indent_unit() const;
	void _goto_end();
	void _place(const CodeSnippet &in_snippet, const Vector<String> &in_args, const String &in_selection);
	void _start_walk(const CodeSnippetResult &in_result, int in_line, int in_column);
	void _select_hole(int in_index);
	void _sync_current_hole();
	bool _is_walk_valid() const;
	void _on_menu_pressed(int in_id_arg);
	void _on_name_confirmed();

public:
	void set_group(const String &in_group_arg) { group = in_group_arg; }

	// Expands the name before the caret, and the words after it fill the placeholders. It is false
	// when nothing is typed there, the text is selected, or no snippet has that name.
	// The answer says whether it expanded, which show_menu needs to choose between the two.
	bool expand_typed_name();

	// Replaces the selection, or inserts at the caret. The selection fills {selection}.
	void insert(const CodeSnippet &in_snippet, const Vector<String> &in_args = Vector<String>());

	// Expands the typed name, or lists the snippets of the group.
	void show_menu();

	// Tab goes to the next hole and Shift+Tab to the one before. It is false when the key is
	// not for the walk, so the code area handles it as it does without one.
	// The answer says whether the key was used, which the caller needs to accept the event.
	bool handle_key(const Ref<InputEventKey> &in_key);
	bool jump(bool in_forward);

	// The selection written as a snippet body that expands at any depth.
	[[nodiscard]] String get_selection_as_body() const;

	void ask_name();
	Error save_snippet(const String &in_name_arg, const String &in_body);

	explicit CodeSnippetTool(CodeEdit *in_edit);
};

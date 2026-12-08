/**************************************************************************/
/*  code_snippet_tool.cpp                                                 */

#include "code_snippet_tool.h"

#include "core/error/error_list.h"
#include "core/input/input_event.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_toaster.h"
#include "scene/ui/code_edit.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/popup_menu.h"

namespace {

// It starts with a dot so the file dock and the export leave it out.
constexpr const char *SNIPPET_FILE = "res://.code_snippets.json";

int _get_indent_length(const String &in_line) {
	int length = 0;
	while (length < in_line.length() && (in_line[length] == ' ' || in_line[length] == '\t')) {
		length++;
	}
	return length;
}

} // namespace

String CodeSnippetTool::_read_file() const {
	return FileAccess::exists(SNIPPET_FILE) ? FileAccess::get_file_as_string(SNIPPET_FILE) : String();
}

String CodeSnippetTool::_get_indent_unit() const {
	return edit->is_indent_using_spaces() ? String(" ").repeat(edit->get_indent_size()) : String("\t");
}

void CodeSnippetTool::_goto_end() {
	holes.clear();
	edit->deselect();
	edit->set_caret_line(end.y);
	edit->set_caret_column(end.x);
}

void CodeSnippetTool::_place(const CodeSnippet &in_snippet, const Vector<String> &in_args, const String &in_selection) {
	edit->remove_secondary_carets();
	const bool has_selection = edit->has_selection();
	const int line = has_selection ? edit->get_selection_from_line() : edit->get_caret_line();
	const int column = has_selection ? edit->get_selection_from_column() : edit->get_caret_column();
	const String text = edit->get_line(line);
	const CodeSnippetResult result = CodeSnippets::expand(in_snippet, { in_args, in_selection, text.substr(0, _get_indent_length(text)), _get_indent_unit() });
	edit->begin_complex_operation();
	edit->insert_text_at_caret(result.text);
	edit->end_complex_operation();
	_start_walk(result, line, column);
}

void CodeSnippetTool::_start_walk(const CodeSnippetResult &in_result, int in_line, int in_column) {
	// Only the first line of the text starts after what was already on the line.
	const auto get_absolute = [&](int in_index) {
		const Point2i position = CodeSnippets::get_position(in_result.text, in_index);
		return Point2i(position.y == 0 ? in_column + position.x : position.x, in_line + position.y);
	};
	holes.clear();
	for (const CodeSnippetHole &hole : in_result.holes) {
		const Point2i at = get_absolute(hole.start);
		holes.push_back({ at.y, at.x, hole.length });
	}
	end = get_absolute(in_result.end);
	line_count = edit->get_line_count();
	if (holes.is_empty()) {
		_goto_end();
	} else {
		_select_hole(0);
	}
}

void CodeSnippetTool::_select_hole(int in_index) {
	current = in_index;
	const Hole &hole = holes[in_index];
	edit->deselect();
	edit->set_caret_line(hole.line);
	edit->set_caret_column(hole.column);
	if (hole.length > 0) {
		edit->select(hole.line, hole.column, hole.line, hole.column + hole.length);
	}
	line_length = edit->get_line(hole.line).length();
}

// What the person typed in the hole moves the places after it on the same line.
void CodeSnippetTool::_sync_current_hole() {
	Hole &hole = holes.write[current];
	const int old_end = hole.column + hole.length;
	const int delta = edit->get_line(hole.line).length() - line_length;
	hole.length += delta;
	for (Hole &other : holes) {
		if (&other != &hole && other.line == hole.line && other.column >= old_end) {
			other.column += delta;
		}
	}
	if (end.y == hole.line && end.x >= old_end) {
		end.x += delta;
	}
}

// A walk ends when the caret leaves the hole or the lines change, since the places are then stale.
// A hole that was typed in is wider or narrower by the change in the line length.
bool CodeSnippetTool::_is_walk_valid() const {
	if (holes.is_empty() || edit->get_line_count() != line_count) {
		return false;
	}
	const Hole &hole = holes[current];
	const int hole_end = hole.column + hole.length + edit->get_line(hole.line).length() - line_length;
	return edit->get_caret_line() == hole.line && edit->get_caret_column() >= hole.column && edit->get_caret_column() <= hole_end;
}

bool CodeSnippetTool::jump(bool in_forward) {
	if (!_is_walk_valid()) {
		holes.clear();
		return false;
	}
	const int target = current + (in_forward ? 1 : -1);
	if (target < 0) {
		return false;
	}
	_sync_current_hole();
	if (target >= holes.size()) {
		_goto_end();
	} else {
		_select_hole(target);
	}
	return true;
}

bool CodeSnippetTool::handle_key(const Ref<InputEventKey> &in_key) {
	const bool is_plain_tab = in_key->is_pressed() && in_key->get_keycode() == Key::TAB && !in_key->is_command_or_control_pressed() && !in_key->is_alt_pressed();
	// A shown completion list owns Tab.
	if (holes.is_empty() || !is_plain_tab || edit->get_code_completion_selected_index() >= 0) {
		return false;
	}
	return jump(!in_key->is_shift_pressed());
}

bool CodeSnippetTool::expand_typed_name() {
	if (edit->has_selection()) {
		return false;
	}
	const int line = edit->get_caret_line();
	const int column = edit->get_caret_column();
	const String text = edit->get_line(line);
	const int start = _get_indent_length(text);
	if (column <= start) {
		return false;
	}
	const Vector<String> words = text.substr(start, column - start).split(" ", false);
	if (words.is_empty()) {
		return false;
	}
	for (const CodeSnippet &snippet : CodeSnippets::get_for_group(group, _read_file())) {
		if (snippet.name == words[0]) {
			edit->select(line, start, line, column);
			_place(snippet, words.slice(1), String());
			return true;
		}
	}
	return false;
}

void CodeSnippetTool::insert(const CodeSnippet &in_snippet, const Vector<String> &in_args) {
	_place(in_snippet, in_args, edit->get_selected_text());
}

void CodeSnippetTool::show_menu() {
	if (expand_typed_name()) {
		return;
	}
	if (menu == nullptr) {
		menu = heap_new(PopupMenu);
		menu->connect(SCENE_NAME(id_pressed), member_callable(this, &CodeSnippetTool::_on_menu_pressed));
		add_child(menu);
	}
	listed = CodeSnippets::get_for_group(group, _read_file());
	menu->clear();
	for (int i = 0; i < listed.size(); i++) {
		const CodeSnippet &snippet = listed[i];
		menu->add_item(snippet.description.is_empty() ? snippet.name : vformat("%s  %s", snippet.name, snippet.description), i);
	}
	menu->set_position(edit->get_screen_position() + edit->get_caret_draw_pos());
	menu->reset_size();
	menu->popup();
}

void CodeSnippetTool::_on_menu_pressed(int in_id_arg) {
	RETURN_IF_BAD_INDEX(in_id_arg, listed.size());
	insert(listed[in_id_arg]);
	member_callable((Control *)edit, &Control::grab_focus).call_deferred(false);
}

String CodeSnippetTool::get_selection_as_body() const {
	const String first_line = edit->get_line(edit->get_selection_from_line());
	return CodeSnippets::dedent(edit->get_selected_text(), first_line.substr(0, _get_indent_length(first_line)), _get_indent_unit());
}

void CodeSnippetTool::ask_name() {
	if (!edit->has_selection()) {
		EditorToaster::get_singleton()->popup_str(TTR("Select the text to save as a snippet."), EditorToaster::SEVERITY_WARNING);
		return;
	}
	// The selection can change while the dialog is open.
	pending_body = get_selection_as_body();
	if (name_dialog == nullptr) {
		name_dialog = heap_new(ConfirmationDialog);
		name_dialog->set_title(TTR("Save as Snippet"));
		name_edit = heap_new(LineEdit);
		name_edit->set_placeholder(TTR("Snippet name"));
		name_dialog->add_child(name_edit);
		name_dialog->register_text_enter(name_edit);
		name_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &CodeSnippetTool::_on_name_confirmed));
		add_child(name_dialog);
	}
	name_edit->clear();
	name_dialog->popup_centered(Size2i(360, 0) * EDSCALE);
	name_edit->grab_focus();
}

void CodeSnippetTool::_on_name_confirmed() {
	const String name = name_edit->get_text().strip_edges();
	bool is_replaced = false;
	for (const CodeSnippet &snippet : CodeSnippets::read_file(_read_file())) {
		is_replaced = is_replaced || snippet.name == name;
	}
	member_callable((Control *)edit, &Control::grab_focus).call_deferred(false);
	switch (save_snippet(name, pending_body)) {
		case OK: {
			EditorToaster::get_singleton()->popup_str(vformat(is_replaced ? TTR("Replaced the snippet \"%s\".") : TTR("Saved the snippet \"%s\"."), name));
		} break;
		case ERR_INVALID_PARAMETER: {
			EditorToaster::get_singleton()->popup_str(TTR("A snippet needs a name of one word."), EditorToaster::SEVERITY_WARNING);
		} break;
		case ERR_FILE_CORRUPT: {
			EditorToaster::get_singleton()->popup_str(TTR("The project snippet file is not valid JSON, so it was left as it is."), EditorToaster::SEVERITY_ERROR);
		} break;
		default: {
			EditorToaster::get_singleton()->popup_str(TTR("The project snippet file cannot be written."), EditorToaster::SEVERITY_ERROR);
		}
	}
}

Error CodeSnippetTool::save_snippet(const String &in_name_arg, const String &in_body) {
	if (!CodeSnippets::is_valid_name(in_name_arg) || in_body.is_empty()) {
		return ERR_INVALID_PARAMETER;
	}
	CodeSnippet snippet;
	snippet.name = in_name_arg;
	snippet.group = group;
	// shortcut: text that holds the end mark takes effect as the mark when inserted. Escape it if that matters.
	snippet.body = in_body.replace("{", "{{");
	// A file that cannot be read is left as it is, because saving would replace the snippets in it.
	const String text = CodeSnippets::add_to_file(_read_file(), snippet);
	if (text.is_empty()) {
		return ERR_FILE_CORRUPT;
	}
	const Ref<FileAccess> out = FileAccess::open(SNIPPET_FILE, FileAccess::WRITE);
	if (out.is_null()) {
		return ERR_FILE_CANT_WRITE;
	}
	out->store_string(text);
	return OK;
}

CodeSnippetTool::CodeSnippetTool(CodeEdit *in_edit) :
		edit(in_edit) {
}

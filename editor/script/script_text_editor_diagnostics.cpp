/**************************************************************************/
/*  script_text_editor_diagnostics.cpp                                    */

#include "script_text_editor.h"

#include "core/io/resource_loader.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/script/script_text_editor_rules.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/stage.h"
#include "scene/ui/rich_text_label.h"

namespace ScriptDiagnosticsView {

// Lines of one warning that get the highlight. A longer warning only marks its first line.
constexpr int MAX_HIGHLIGHTED_LINES = 20;

// The gutter that gets the plain number color when type safe lines are not marked.
constexpr int PLAIN_NUMBER_GUTTER = 1;

struct ErrorOrder {
	bool operator()(const EditorLanguage::ScriptError &in_first, const EditorLanguage::ScriptError &in_second) const {
		if (in_first.start_line == in_second.start_line) {
			return in_first.start_column < in_second.start_column;
		}
		return in_first.start_line < in_second.start_line;
	}
};

Color editor_color(Control *in_from, const StringName &in_name) {
	return in_from->get_theme_color(in_name, EditorStringName(Editor));
}

// A table cell with colored text. The text links to something when a meta is given.
void add_colored_cell(RichTextLabel *in_label, const Color &in_color, const String &in_text, const Variant &in_meta = Variant()) {
	const bool linked = in_meta.get_type() != Variant::NIL;
	in_label->push_cell();
	if (linked) {
		in_label->push_meta(in_meta);
	}
	in_label->push_color(in_color);
	in_label->add_text(in_text);
	in_label->pop();
	if (linked) {
		in_label->pop();
	}
	in_label->pop();
}

void add_plain_cell(RichTextLabel *in_label, const String &in_text, bool in_end_line) {
	in_label->push_cell();
	in_label->add_text(in_text);
	if (in_end_line) {
		in_label->add_newline();
	}
	in_label->pop();
}

// The path of a node below the scene root, written with the name of the root in front.
String scene_path_of(Entity *in_root, Object *in_object) {
	const String root_name = in_root->get_name();
	if (in_root == in_object) {
		return root_name;
	}
	return root_name + "/" + String(in_root->get_path_to(Object::cast_to<Entity>(in_object)));
}

template <typename Item>
ScriptTextRules::Span span_in_text(CodeEdit *in_edit, const Item &in_item) {
	return ScriptTextRules::clamp_span(in_item.start_line, in_item.start_column, in_item.end_line, in_item.end_column, in_edit->get_line_count(), [in_edit](int in_line) { return in_edit->get_line(in_line).length(); });
}

} // namespace ScriptDiagnosticsView

void ScriptTextEditor::_show_errors_panel(bool in_show) {
	errors_panel->set_visible(in_show);
}

bool ScriptTextEditor::_warning_clicked(const Variant &in_line) {
	if (CodeEditorBase::_warning_clicked(in_line)) {
		return true;
	}
	if (in_line.get_type() != Variant::DICTIONARY) {
		return false;
	}

	Dictionary meta = in_line.operator Dictionary();
	const int line = meta["line"].operator int64_t();
	const String code = meta["code"].operator String();
	const String quote = GET_EDITOR_SETTING("text_editor/completion/use_single_quotes") ? "'" : "\"";

	CodeEdit *edit = _edit();
	const String above = line > 0 ? edit->get_line(line - 1) : "";
	if (ScriptTextRules::has_ignore_annotation(above)) {
		const ScriptTextRules::IgnoreEdit extension = ScriptTextRules::extend_ignore_annotation(above, code, quote);
		edit->insert_text(extension.text, line - 1, extension.column);
	} else {
		ScriptTextRules::IndentStyle indent;
		indent.level = edit->get_indent_level(line);
		indent.size = edit->get_indent_size();
		indent.spaces = edit->is_indent_using_spaces();
		edit->insert_line_at(line, ScriptTextRules::new_ignore_line(code, quote, indent));
	}

	_validate_script();
	return true;
}

void ScriptTextEditor::_error_clicked(const Variant &in_line) {
	if (in_line.get_type() == Variant::INT) {
		goto_line_centered(in_line.operator int64_t());
		return;
	}
	if (in_line.get_type() != Variant::DICTIONARY) {
		return;
	}

	const Dictionary place = in_line;
	const String path = place.get("path", String());
	const int line = place.get("line", 0);
	const int column = place.get("column", 0);
	if (path.is_empty()) {
		goto_line_centered(line, column);
		return;
	}

	Ref<Resource> target = ResourceLoader::load(path);
	if (target.is_null()) {
		EditorNode::get_singleton()->show_warning(TTR("Could not load file at:") + "\n\n" + path, TTR("Error!"));
		return;
	}
	ScriptEditor::get_singleton()->edit(target, line, column);
}

// Errors that belong to other scripts are kept apart, because they show under their own heading and
// must not move the error marker of this script.
void ScriptTextEditor::_set_aside_foreign_errors(const String &in_script_path) {
	List<EditorLanguage::ScriptError>::Element *item = findings.errors.front();
	while (item) {
		List<EditorLanguage::ScriptError>::Element *following = item->next();
		if (item->get().path != in_script_path) {
			findings.errors_in_other_scripts[item->get().path].push_back(item->get());
			item->erase();
		}
		item = following;
	}
}

void ScriptTextEditor::_show_first_error() {
	const EditorLanguage::ScriptError &first = findings.errors.front()->get();
	code_editor->set_error_pos(first.start_line - 1, first.start_column - 1);

	const Point2i shown = code_editor->get_pos_for_display(code_editor->get_error_pos());
	const String hint = vformat(TTR("Error at ([hint=Line %d, column %d]%d, %d[/hint]):"), shown.x, shown.y, shown.x, shown.y);
	code_editor->set_error(hint + " " + first.message.replace("[", "[lb]"));
}

void ScriptTextEditor::_accept_valid_script(const String &in_text, const Ref<Script> &in_script, const List<String> &in_entries) {
	code_editor->set_error("");
	if (!in_script->is_tool()) {
		in_script->set_source_code(in_text);
		in_script->update_exports();
		_edit()->get_syntax_highlighter()->update_cache();
	}
	functions.clear();
	for (const String &entry : in_entries) {
		functions.push_back(entry);
	}
}

void ScriptTextEditor::_reject_invalid_script(const String &in_script_path) {
	findings.errors.sort_custom<ScriptDiagnosticsView::ErrorOrder>();
	_set_aside_foreign_errors(in_script_path);
	if (!findings.errors.is_empty()) {
		_show_first_error();
	}
}

void ScriptTextEditor::_refresh_findings_views() {
	_update_connected_methods();
	_update_warnings();
	_update_errors();
	_update_background_color();
}

void ScriptTextEditor::_validate_script() {
	const String text = _edit()->get_text();
	List<String> function_entries;

	findings.warnings.clear();
	findings.errors.clear();
	findings.errors_in_other_scripts.clear();
	findings.safe_lines.clear();

	const Ref<Script> script = edited_res;
	EditorLanguage *language = script->get_language()->get_editor_language();
	validation_success = language->validate(text, script->get_path(), &findings.errors, &findings.warnings, &function_entries, &findings.safe_lines);
	if (validation_success) {
		_accept_valid_script(text, script, function_entries);
	} else {
		_reject_invalid_script(script->get_path());
	}

	_refresh_findings_views();
	_assign_pending_exports();
	TextEditorBase::_validate_script();
}

bool ScriptTextEditor::_write_missing_connections() {
	Entity *root = get_stage()->get_edited_scene_root();
	if (!root || findings.missing_connections.is_empty()) {
		return false;
	}
	const Color color = ScriptDiagnosticsView::editor_color(warnings_panel, CACHED_NAME("warning_color"));
	warnings_panel->push_table(1);
	for (const Connection &missing : findings.missing_connections) {
		const String from = ScriptDiagnosticsView::scene_path_of(root, missing.signal.get_object());
		const String to = ScriptDiagnosticsView::scene_path_of(root, missing.callable.get_object());
		const String message = vformat(TTR("Missing connected method '%s' for signal '%s' from node '%s' to node '%s'."), missing.callable.get_method(), missing.signal.get_name(), from, to);
		ScriptDiagnosticsView::add_colored_cell(warnings_panel, color, message);
	}
	warnings_panel->pop();
	return true;
}

void ScriptTextEditor::_write_script_warnings() {
	const Color warning_color = ScriptDiagnosticsView::editor_color(warnings_panel, CACHED_NAME("warning_color"));
	const Color ignore_color = ScriptDiagnosticsView::editor_color(warnings_panel, CACHED_NAME("accent_color")).lerp(ScriptDiagnosticsView::editor_color(warnings_panel, CACHED_NAME("mono_color")), 0.5f);

	warnings_panel->push_table(3);
	for (const EditorLanguage::Warning &warning : findings.warnings) {
		Dictionary ignore_target;
		ignore_target["line"] = warning.start_line - 1;
		ignore_target["code"] = warning.string_code.to_lower();
		ScriptDiagnosticsView::add_colored_cell(warnings_panel, ignore_color, TTR("[Ignore]"), ignore_target);
		ScriptDiagnosticsView::add_colored_cell(warnings_panel, warning_color, vformat(TTR("Line %d (%s):"), warning.start_line, warning.string_code), warning.start_line - 1);
		ScriptDiagnosticsView::add_plain_cell(warnings_panel, warning.message, true);
	}
	warnings_panel->pop();
}

void ScriptTextEditor::_update_warnings() {
	warnings_panel->clear();
	const bool listed_missing = _write_missing_connections();

	int count = findings.warnings.size();
	if (listed_missing) {
		count += findings.missing_connections.size();
	}
	code_editor->set_warning_count(count);

	if (listed_missing) {
		warnings_panel->add_newline();
	}
	_write_script_warnings();
}

void ScriptTextEditor::_write_errors_of_this_script() {
	const Color color = ScriptDiagnosticsView::editor_color(warnings_panel, CACHED_NAME("error_color"));
	errors_panel->push_table(2);
	for (const EditorLanguage::ScriptError &error : findings.errors) {
		ScriptDiagnosticsView::add_colored_cell(errors_panel, color, vformat(TTR("Line %d:"), error.start_line), error.start_line - 1);
		ScriptDiagnosticsView::add_plain_cell(errors_panel, error.message, true);
	}
	errors_panel->pop();
}

// The path of a script with errors heads its list, and a click on it opens the script.
static void write_script_heading(RichTextLabel *in_panel, const String &in_path) {
	Dictionary target;
	target["path"] = in_path;
	target["line"] = 0;
	in_panel->add_newline();
	in_panel->add_newline();
	in_panel->push_meta(target);
	in_panel->add_text(in_path + ":");
	in_panel->pop();
	in_panel->add_newline();
}

void ScriptTextEditor::_write_errors_of_other_scripts() {
	RichTextLabel *panel = errors_panel;
	const Color color = ScriptDiagnosticsView::editor_color(panel, CACHED_NAME("error_color"));
	for (const KeyValue<String, List<EditorLanguage::ScriptError>> &entry : findings.errors_in_other_scripts) {
		write_script_heading(panel, entry.key);

		panel->push_indent(1);
		panel->push_table(2);
		for (const EditorLanguage::ScriptError &error : entry.value) {
			Dictionary target;
			target["path"] = entry.key;
			target["line"] = error.start_line - 1;
			target["column"] = error.start_column - 1;
			ScriptDiagnosticsView::add_colored_cell(panel, color, vformat(TTR("Line %d:"), error.start_line), target);
			ScriptDiagnosticsView::add_plain_cell(panel, error.message, false);
		}
		panel->pop();
		panel->pop();
	}
}

void ScriptTextEditor::_color_line_numbers() {
	CodeEdit *edit = _edit();
	const int line_count = edit->get_line_count();
	if (!GET_EDITOR_SETTING("text_editor/appearance/gutters/highlight_type_safe_lines")) {
		for (int line = 0; line < line_count; line++) {
			edit->set_line_gutter_item_color(line, ScriptDiagnosticsView::PLAIN_NUMBER_GUTTER, palette.number);
		}
		return;
	}

	const Vector<bool> safe = ScriptTextRules::safe_number_lines(line_count, findings.safe_lines, [edit](int in_line) {
		return edit->is_in_comment(in_line) != -1 || edit->get_line(in_line).strip_edges().is_empty();
	});
	for (int line = 0; line < line_count; line++) {
		edit->set_line_gutter_item_color(line, line_number_gutter, safe[line] ? palette.safe_number : palette.number);
	}
}

void ScriptTextEditor::_update_errors() {
	code_editor->set_error_count(findings.errors.size());
	errors_panel->clear();
	_write_errors_of_this_script();
	_write_errors_of_other_scripts();
	_color_line_numbers();
}

void ScriptTextEditor::_mark_warning_ranges(CodeEdit *in_edit) {
	if (palette.warning_line.a == 0.0 && palette.warning_underline.a == 0.0) {
		return;
	}
	for (const EditorLanguage::Warning &warning : findings.warnings) {
		const ScriptTextRules::Span span = ScriptDiagnosticsView::span_in_text(in_edit, warning);
		if (palette.warning_underline.a != 0.0) {
			in_edit->add_underline(palette.warning_underline, span.start_line, span.start_column, span.end_line, span.end_column);
		}
		if (palette.warning_line.a == 0.0) {
			continue;
		}
		in_edit->set_line_background_color(in_edit->get_folded_line_header(span.start_line), palette.warning_line);
		if (span.end_line - span.start_line >= ScriptDiagnosticsView::MAX_HIGHLIGHTED_LINES) {
			continue;
		}
		for (int line = span.start_line + 1; line <= span.end_line; line++) {
			in_edit->set_line_background_color(line, palette.warning_line);
		}
	}
}

void ScriptTextEditor::_mark_error_ranges(CodeEdit *in_edit) {
	if (palette.marked_line.a == 0.0 && palette.error_underline.a == 0.0) {
		return;
	}
	for (const EditorLanguage::ScriptError &error : findings.errors) {
		const ScriptTextRules::Span span = ScriptDiagnosticsView::span_in_text(in_edit, error);
		if (palette.error_underline.a != 0.0) {
			in_edit->add_underline(palette.error_underline, span.start_line, span.start_column, span.end_line, span.end_column);
		}
		if (palette.marked_line.a != 0.0) {
			in_edit->set_line_background_color(in_edit->get_folded_line_header(span.start_line), palette.marked_line);
		}
	}
}

void ScriptTextEditor::_update_background_color() {
	CodeEdit *edit = _edit();
	for (int line = 0; line < edit->get_line_count(); line++) {
		const bool folded_region = edit->is_line_code_region_start(line) && edit->is_line_folded(line);
		edit->set_line_background_color(line, folded_region ? palette.folded_region : Color(0, 0, 0, 0));
	}
	edit->clear_underlines();

	_mark_warning_ranges(edit);
	_mark_error_ranges(edit);
}

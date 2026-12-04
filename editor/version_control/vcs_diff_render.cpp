/**************************************************************************/
/*  vcs_diff_render.cpp                                                   */

#include "vcs_diff_render.h"

#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "scene/scene_string_names.h"

namespace vcs_diff_render {

namespace {

Color editor_color(const StringName &in_name) {
	return EditorNode::get_singleton()->get_editor_theme()->get_color(in_name, EditorStringName(Editor));
}

// Unchanged lines are dimmed so that the changed ones stand out.
Color unchanged_color() {
	const Color text = EditorNode::get_singleton()->get_editor_theme()->get_color(SCENE_NAME(font_color), CACHED_NAME("Label"));
	return text * Color(1, 1, 1, 0.6);
}

Ref<Font> editor_font(const StringName &in_name) {
	return EditorNode::get_singleton()->get_editor_theme()->get_font(in_name, EditorStringName(EditorFonts));
}

void open_heading(RichTextLabel *in_out) {
	in_out->push_font(editor_font(CACHED_NAME("doc_bold")));
	in_out->push_color(editor_color(CACHED_NAME("accent_color")));
}

void close_heading(RichTextLabel *in_out) {
	in_out->pop();
	in_out->pop();
}

void add_line(RichTextLabel *in_out, const String &in_label, const String &in_value) {
	in_out->add_text(in_label + " " + in_value);
	in_out->add_newline();
}

void add_cell(RichTextLabel *in_out, const Color &in_color, const String &in_text) {
	in_out->push_cell();
	in_out->push_color(in_color);
	in_out->add_text(in_text);
	in_out->pop();
	in_out->pop();
}

void add_empty_cells(RichTextLabel *in_out, int in_count) {
	for (int i = 0; i < in_count; i++) {
		in_out->push_cell();
		in_out->pop();
	}
}

// A line number of the unified view. A line on one side only has no number on
// the other.
void add_number_cell(RichTextLabel *in_out, const Color &in_color, int in_line_no) {
	in_out->push_cell();
	in_out->push_color(in_color);
	in_out->push_indent(1);
	in_out->add_text(in_line_no >= 0 ? itos(in_line_no) : String());
	in_out->pop();
	in_out->pop();
	in_out->pop();
}

struct Side {
	int line_no;
	Color color;
	const char *marker;
	const String &text;
};

// Half of a split row. It is left blank where that file has no such line.
void add_side(RichTextLabel *in_out, const Side &in_side) {
	if (in_side.line_no < 0) {
		add_empty_cells(in_out, 3);
		return;
	}
	add_cell(in_out, in_side.color, itos(in_side.line_no));
	add_cell(in_out, in_side.color, in_side.marker);
	add_cell(in_out, in_side.color, in_side.text);
}

void draw_split(RichTextLabel *in_out, const List<EditorVCSInterface::DiffLine> &in_lines) {
	// Read once, so this view follows a theme change only after a restart.
	static const Color removed = editor_color(CACHED_NAME("error_color"));
	static const Color added = editor_color(CACHED_NAME("success_color"));
	static const Color unchanged = unchanged_color();

	// Number, marker and code, once for each file.
	in_out->push_table(6);
	in_out->set_table_column_expand(2, true);
	in_out->set_table_column_expand(5, true);
	for (const EditorVCSInterface::DiffLine &row : vcs_rules::pair_diff_lines(in_lines)) {
		const bool changed = row.status != " ";
		add_side(in_out, { row.old_line_no, changed ? removed : unchanged, changed ? "-|" : " |", row.old_text });
		add_side(in_out, { row.new_line_no, changed ? added : unchanged, changed ? "+|" : " |", row.new_text });
	}
	in_out->pop();
}

Color status_color(const String &in_status) {
	if (in_status == "+") {
		return editor_color(CACHED_NAME("success_color"));
	}
	if (in_status == "-") {
		return editor_color(CACHED_NAME("error_color"));
	}
	return unchanged_color();
}

void draw_unified(RichTextLabel *in_out, const List<EditorVCSInterface::DiffLine> &in_lines) {
	// Old number, new number, marker and code.
	in_out->push_table(4);
	in_out->set_table_column_expand(3, true);
	for (const EditorVCSInterface::DiffLine &line : in_lines) {
		const Color color = status_color(line.status);
		add_number_cell(in_out, color, line.old_line_no);
		add_number_cell(in_out, color, line.new_line_no);
		add_cell(in_out, color, line.status.is_empty() ? String(" |") : line.status + "|");
		add_cell(in_out, color, line.content.strip_edges(false, true));
	}
	in_out->pop();
}

void draw_hunk(RichTextLabel *in_out, const EditorVCSInterface::DiffHunk &in_hunk, ViewType in_view) {
	in_out->add_newline();
	in_out->append_text(vformat("[center]@@ %d,%d %d,%d @@[/center]", in_hunk.old_start, in_hunk.old_lines, in_hunk.new_start, in_hunk.new_lines));
	in_out->add_newline();
	switch (in_view) {
		case DIFF_VIEW_TYPE_SPLIT:
			draw_split(in_out, in_hunk.diff_lines);
			break;
		case DIFF_VIEW_TYPE_UNIFIED:
			draw_unified(in_out, in_hunk.diff_lines);
			break;
	}
	in_out->add_newline();
}

} // namespace

void draw_commit_header(RichTextLabel *in_out, const vcs_rules::CommitHeader &in_header) {
	open_heading(in_out);
	add_line(in_out, TTR("Commit:"), in_header.id);
	add_line(in_out, TTR("Author:"), in_header.author);
	add_line(in_out, TTR("Date:"), in_header.date);
	if (!in_header.subtitle.is_empty()) {
		add_line(in_out, TTR("Subtitle:"), in_header.subtitle);
	}
	in_out->add_newline();
	close_heading(in_out);
}

void draw_file(RichTextLabel *in_out, const EditorVCSInterface::DiffFile &in_file, ViewType in_view) {
	open_heading(in_out);
	in_out->add_text(TTR("File:") + " " + in_file.new_file);
	close_heading(in_out);

	in_out->push_font(editor_font(CACHED_NAME("status_source")));
	for (const EditorVCSInterface::DiffHunk &hunk : in_file.diff_hunks) {
		draw_hunk(in_out, hunk, in_view);
	}
	in_out->pop();
	in_out->add_newline();
}

} // namespace vcs_diff_render

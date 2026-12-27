/**************************************************************************/
/*  script_editor_debugger_errors.cpp                                     */

#include "core/object/callable_mp.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "core/version.h"
#include "editor/debugger/debugger_text.h"
#include "editor/debugger/script_editor_debugger.h"
#include "editor/editor_log.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/tree.h"
#include "systems/display/display_system.h"

namespace {

Button *add_list_button(Control *in_bar, const String &in_text, const Callable &in_pressed) {
	Button *button = heap_new(Button);
	button->set_text(in_text);
	button->set_disabled(true);
	button->connect(SCENE_NAME(pressed), in_pressed);
	in_bar->add_child(button);
	return button;
}

void paint_error_row(const Control *in_owner, TreeItem *r_row, bool in_warning) {
	r_row->set_icon(0, in_owner->get_editor_theme_icon(in_warning ? CACHED_NAME("Warning") : CACHED_NAME("Error")));
	const Color color = in_owner->get_theme_color(in_warning ? CACHED_NAME("warning_color") : CACHED_NAME("error_color"), EditorStringName(Editor));
	r_row->set_custom_color(0, color);
	r_row->set_custom_color(1, color);
}

// The language that owns the source file. A file that no script language
// claims is engine code.
String language_of(const String &in_file) {
	const String extension = in_file.get_extension();
	for (int i = 0; i < ScriptSystem::get_language_count(); ++i) {
		ScriptLanguage *language = ScriptSystem::get_language(i);
		if (extension == language->get_extension()) {
			return language->get_name();
		}
	}
	return "C++";
}

TreeItem *add_detail(Tree *in_tree, TreeItem *in_row, const String &in_label, const String &in_text) {
	TreeItem *detail = in_tree->create_item(in_row);
	detail->set_text(0, in_label);
	detail->set_text(1, in_text);
	detail->set_text_alignment(0, HORIZONTAL_ALIGNMENT_LEFT);
	return detail;
}

} // namespace

void ScriptEditorDebugger::_build_errors_tab() {
	errors.page = heap_new(VBoxContainer);
	errors.page->set_name(TTRC("Errors"));

	HBoxContainer *bar = heap_new(HBoxContainer);
	errors.page->add_child(bar);
	errors.expand_all = add_list_button(bar, TTRC("Expand All"), member_callable(this, &ScriptEditorDebugger::_expand_errors_list));
	errors.collapse_all = add_list_button(bar, TTRC("Collapse All"), member_callable(this, &ScriptEditorDebugger::_collapse_errors_list));
	Control *spacer = heap_new(Control);
	spacer->set_h_size_flags(SIZE_EXPAND_FILL);
	bar->add_child(spacer);
	errors.clear = add_list_button(bar, TTRC("Clear"), member_callable(this, &ScriptEditorDebugger::_clear_errors_list));
	errors.clear->set_h_size_flags(SIZE_SHRINK_BEGIN);

	Tree *tree = heap_new(Tree);
	errors.tree = tree;
	tree->set_columns(2);
	// The first column holds the time and never clips it.
	tree->set_column_expand(0, false);
	tree->set_column_custom_minimum_width(0, 140);
	tree->set_column_clip_content(0, false);
	tree->set_column_expand(1, true);
	tree->set_column_clip_content(1, true);
	tree->set_select_mode(Tree::SELECT_ROW);
	tree->set_hide_root(true);
	tree->set_v_size_flags(SIZE_EXPAND_FILL);
	tree->set_allow_rmb_select(true);
	tree->set_allow_reselect(true);
	tree->set_theme_type_variation("TreeSecondary");
	tree->connect(SCENE_NAME(item_selected), member_callable(this, &ScriptEditorDebugger::_error_selected));
	tree->connect("item_activated", member_callable(this, &ScriptEditorDebugger::_error_activated));
	tree->connect("item_mouse_selected", member_callable(this, &ScriptEditorDebugger::_error_tree_item_rmb_selected));
	errors.page->add_child(tree);

	errors.menu = heap_new(PopupMenu);
	errors.menu->connect(SCENE_NAME(id_pressed), member_callable(this, &ScriptEditorDebugger::_item_menu_id_pressed));
	tree->add_child(errors.menu);

	tabs->add_child(errors.page);
}

void ScriptEditorDebugger::_theme_errors_tab() {
	const Ref<Font> source_font = get_theme_font(CACHED_NAME("output_source"), EditorStringName(EditorFonts));
	if (source_font.is_valid()) {
		errors.tree->add_theme_font_override("font", source_font);
	}
	errors.tree->add_theme_font_size_override("font_size", get_theme_font_size(CACHED_NAME("output_source_size"), EditorStringName(EditorFonts)));

	const TreeItem *root = errors.tree->get_root();
	for (TreeItem *row = root ? root->get_first_child() : nullptr; row; row = row->get_next()) {
		if (row->has_meta("_is_warning")) {
			paint_error_row(this, row, true);
		} else if (row->has_meta("_is_error")) {
			paint_error_row(this, row, false);
		}
	}
}

void ScriptEditorDebugger::update_tabs() {
	const int tab = tabs->get_tab_idx_from_control(errors.page);
	if (errors.error_count == 0 && errors.warning_count == 0) {
		errors.page->set_name(TTRC("Errors"));
		tabs->set_tab_icon(tab, Ref<Texture2D>());
		return;
	}

	errors.page->set_name(TTR("Errors") + " (" + itos(errors.error_count + errors.warning_count) + ")");
	StringName icon = CACHED_NAME("ErrorWarning");
	if (errors.error_count == 0) {
		icon = CACHED_NAME("Warning");
	} else if (errors.warning_count == 0) {
		icon = CACHED_NAME("Error");
	}
	tabs->set_tab_icon(tab, get_editor_theme_icon(icon));
}

void ScriptEditorDebugger::_msg_error(uint64_t in_thread_id, const Array &in_data_arg) {
	DebuggerMarshalls::OutputError oe;
	RETURN_IF_MSG(oe.deserialize(in_data_arg) == false, "Failed to deserialize error message");

	TreeItem *row = _add_error_row(oe);
	// The tooltip repeats the rows under the error, so they read without
	// uncollapsing the tree.
	String tooltip = oe.warning ? TTRC("Warning:") : TTRC("Error:");
	tooltip += " " + row->get_text(1) + "\n";
	_add_error_details(row, oe, tooltip);
	_add_call_stack(row, oe, tooltip);
	row->set_tooltip_text(0, tooltip);
	row->set_tooltip_text(1, tooltip);
	_count_error(oe.warning);
	_log_error(oe);
}

void ScriptEditorDebugger::_log_error(const DebuggerMarshalls::OutputError &in_error) {
	// An error raised outside the project points at the script that was running.
	String file = in_error.source_file;
	int line = in_error.source_line;
	if (!file.begins_with("res://") && !in_error.callstack.is_empty()) {
		file = in_error.callstack[0].file;
		line = in_error.callstack[0].line;
	}
	const String message = in_error.error_descr.is_empty() ? in_error.error : in_error.error_descr;
	const String text = vformat("[url]%s:%d[/url] - %s", file.replace("[", "[lb]"), line, message.replace("[", "[lb]"));
	EditorNode::get_log()->add_game_message(text, in_error.warning ? EditorLog::MSG_TYPE_WARNING : EditorLog::MSG_TYPE_ERROR);
}

TreeItem *ScriptEditorDebugger::_add_error_row(const DebuggerMarshalls::OutputError &in_error) {
	TreeItem *root = errors.tree->get_root();
	if (!root) {
		root = errors.tree->create_item();
	}
	TreeItem *row = errors.tree->create_item(root);
	row->set_meta(in_error.warning ? "_is_warning" : "_is_error", true);
	row->set_collapsed(true);
	row->set_text_overrun_behavior(0, TextSystem::OVERRUN_NO_TRIMMING);

	const Array time = { in_error.hr, in_error.min, in_error.sec, in_error.msec };
	bool format_failed;
	row->set_text(0, String("%d:%02d:%02d:%03d").sprintf(time, &format_failed));
	row->set_text_alignment(0, HORIZONTAL_ALIGNMENT_LEFT);
	paint_error_row(this, row, in_error.warning);

	row->set_text(1, DebuggerText::error_title(in_error));
	row->set_autowrap_mode(1, TextSystem::AUTOWRAP_WORD_SMART);
	row->set_autowrap_trim_flags(1, 0);
	return row;
}

void ScriptEditorDebugger::_add_error_details(TreeItem *in_row, const DebuggerMarshalls::OutputError &in_error, String &r_tooltip) {
	const bool is_project_file = in_error.source_file.begins_with("res://");
	// Selecting a row that carries this highlights the line in the script.
	const Array source_meta = { in_error.source_file, in_error.source_line };
	const String language = language_of(in_error.source_file);

	// A custom message takes the title, so the failed condition gets a row.
	if (!in_error.error_descr.is_empty()) {
		// TRANSLATORS: %s is the name of a language, e.g. C++.
		TreeItem *condition = add_detail(errors.tree, in_row, "<" + vformat(TTR("%s Error"), language) + ">", in_error.error);
		r_tooltip += vformat(TTR("%s Error:"), language) + " " + in_error.error + "\n";
		if (is_project_file) {
			condition->set_metadata(0, source_meta);
		}
	}

	const String source = DebuggerText::error_source(in_error);
	// TRANSLATORS: %s is the name of a language, e.g. C++.
	TreeItem *source_row = add_detail(errors.tree, in_row, "<" + vformat(TTR("%s Source"), language) + ">", source);
	r_tooltip += vformat(TTR("%s Source:"), language) + " " + source + "\n";
	if (is_project_file) {
		in_row->set_metadata(0, source_meta);
		source_row->set_metadata(0, source_meta);
	}
}

void ScriptEditorDebugger::_add_call_stack(TreeItem *in_row, const DebuggerMarshalls::OutputError &in_error, String &r_tooltip) {
	for (int i = 0; i < in_error.callstack.size(); i++) {
		const ScriptLanguage::StackInfo &frame = in_error.callstack[i];
		const Array meta = { frame.file, frame.line };
		TreeItem *row = errors.tree->create_item(in_row);
		row->set_metadata(0, meta);

		if (i == 0) {
			row->set_text(0, "<" + TTR("Stack Trace") + ">");
			row->set_text_alignment(0, HORIZONTAL_ALIGNMENT_LEFT);
			// An error raised outside the project points at the script that
			// was running, not at the engine source.
			if (!in_error.source_file.begins_with("res://")) {
				in_row->set_metadata(0, meta);
			}
			r_tooltip += TTR("Stack Trace:") + "\n";
		}

		const String text = DebuggerText::stack_frame(frame);
		r_tooltip += text + "\n";
		row->set_text(1, text);
	}
}

Array ScriptEditorDebugger::list_errors(int in_limit) const {
	Array found;
	const TreeItem *root = errors.tree->get_root();
	for (TreeItem *item = root ? root->get_first_child() : nullptr; item; item = item->get_next()) {
		Dictionary entry;
		entry["warning"] = item->has_meta("_is_warning");
		entry["text"] = item->get_tooltip_text(0);
		found.push_back(entry);
	}
	return found.slice(MAX(0, found.size() - in_limit));
}

void ScriptEditorDebugger::_count_error(bool in_warning) {
	if (errors.warning_count == 0 && errors.error_count == 0) {
		errors.expand_all->set_disabled(false);
		errors.collapse_all->set_disabled(false);
		errors.clear->set_disabled(false);
	}
	if (in_warning) {
		errors.warning_count++;
	} else {
		errors.error_count++;
	}
}

TreeItem *ScriptEditorDebugger::_selected_error() const {
	TreeItem *item = errors.tree->get_selected();
	while (item->get_parent() != errors.tree->get_root()) {
		item = item->get_parent();
	}
	return item;
}

void ScriptEditorDebugger::_error_activated() {
	TreeItem *selected = errors.tree->get_selected();
	if (selected && selected->get_first_child()) {
		selected->set_collapsed(!selected->is_collapsed());
	}
}

void ScriptEditorDebugger::_error_selected() {
	const TreeItem *selected = errors.tree->get_selected();
	if (!selected) {
		return;
	}
	const Array meta = selected->get_metadata(0);
	if (!meta.is_empty()) {
		emit_signal(CACHED_NAME("error_selected"), String(meta[0]), int(meta[1]));
	}
}

void ScriptEditorDebugger::_expand_errors_list() {
	_set_errors_collapsed(false);
}

void ScriptEditorDebugger::_collapse_errors_list() {
	_set_errors_collapsed(true);
}

void ScriptEditorDebugger::_set_errors_collapsed(bool in_collapsed) {
	const TreeItem *root = errors.tree->get_root();
	for (TreeItem *row = root ? root->get_first_child() : nullptr; row; row = row->get_next()) {
		row->set_collapsed(in_collapsed);
	}
}

void ScriptEditorDebugger::_clear_errors_list() {
	errors.tree->clear();
	errors.error_count = 0;
	errors.warning_count = 0;
	emit_signal(CACHED_NAME("errors_cleared"));
	update_tabs();

	errors.expand_all->set_disabled(true);
	errors.collapse_all->set_disabled(true);
	errors.clear->set_disabled(true);
}

void ScriptEditorDebugger::_error_tree_item_rmb_selected(const Vector2 &in_pos_arg, MouseButton in_button) {
	if (in_button != MouseButton::RIGHT) {
		return;
	}

	errors.menu->clear();
	errors.menu->reset_size();
	if (errors.tree->is_anything_selected()) {
		errors.menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("ActionCopy")), TTRC("Copy Error"), ACTION_COPY_ERROR);
		errors.menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("ExternalLink")), TTRC("Open C++ Source on GitHub"), ACTION_OPEN_SOURCE);
	}
	if (errors.menu->get_item_count() > 0) {
		errors.menu->set_position(errors.tree->get_screen_position() + in_pos_arg);
		errors.menu->popup();
	}
}

void ScriptEditorDebugger::_copy_selected_error() {
	DisplaySystem::get_singleton()->clipboard_set(DebuggerText::error_report(_selected_error()));
}

void ScriptEditorDebugger::_open_selected_error_source() {
	// The "C++ Error" row may come first, so the source row is found by name.
	const String label = "<" + TTR("C++ Source") + ">";
	const TreeItem *row = _selected_error()->get_first_child();
	while (row && row->get_text(0) != label) {
		row = row->get_next();
	}
	if (!row) {
		PRINT_EDITOR_WARNING("No C++ source reference is available for this error.");
		return;
	}

	DebuggerText::SourceReference reference;
	RETURN_IF_MSG(!DebuggerText::parse_source_reference(row->get_text(1), reference), "Incorrect C++ source stack trace file:line format (please report).");
	OS::get_singleton()->shell_open(DebuggerText::source_url(reference, ORBLIT_VERSION_HASH, ORBLIT_VERSION_NUMBER));
}

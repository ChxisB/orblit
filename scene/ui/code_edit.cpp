/**************************************************************************/
/*  code_edit.cpp                                                         */

#include "code_edit.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "core/string/string_builder.h"
#include "core/string/translation_system.h"
#include "core/string/ustring.h"
#include "scene/theme/theme_db.h"
#include "systems/display/accessibility_system.h"
#include "systems/rendering/rendering_system.h"

void CodeEdit::_apply_project_settings() {
	symbol_tooltip_timer->set_wait_time(GET_PROJECT_SETTING_CACHED(double, "gui/timers/tooltip_delay_sec"));
}

RID CodeEdit::get_focused_accessibility_element() const {
	const bool selection_valid = code_completion_current_selected >= 0 && code_completion_current_selected < code_completion_options.size();
	if (_has_completion_list() && selection_valid) {
		RID item = code_completion_ac_items[code_completion_current_selected];
		if (item.is_valid()) {
			return item;
		}
	}
	return TextEdit::get_focused_accessibility_element();
}

namespace {

// The fold gutter is a little narrower than a line is tall.
constexpr double FOLD_GUTTER_HEIGHT_DIVISOR = 1.2;

} // namespace

void CodeEdit::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START:
			_on_start();
			break;

		case NOTIFICATION_THEME_CHANGED:
			_on_theme_changed();
			break;

		// The line number text is rebuilt when it is drawn, so a hidden editor
		// can drop it and stay small.
		case NOTIFICATION_TRANSLATION_CHANGED:
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_VISIBILITY_CHANGED:
			_clear_line_number_text_cache();
			break;

		case NOTIFICATION_ACCESSIBILITY_INVALIDATE:
			_forget_completion_accessibility_elements();
			break;

		case NOTIFICATION_ACCESSIBILITY_UPDATE:
			_update_completion_accessibility();
			break;

		case NOTIFICATION_DRAW:
			if (is_caret_visible()) {
				_draw_code_popups();
			}
			break;

		case NOTIFICATION_DRAG_BEGIN:
			cancel_code_completion();
			break;

		case NOTIFICATION_MOUSE_EXIT:
			symbol_tooltip_timer->stop();
			break;
	}
}

void CodeEdit::_on_start() {
	_apply_project_settings();
#ifdef TOOLS_ENABLED
	// Inside the editor a changed setting takes effect without a restart.
	if (Engine::get_singleton()->is_editor_hint()) {
		ProjectSettings::get_singleton()->connect("settings_changed", member_callable(this, &CodeEdit::_apply_project_settings));
	}
#endif // TOOLS_ENABLED
}

void CodeEdit::_on_theme_changed() {
	// The cached line numbers were laid out with the old font.
	_clear_line_number_text_cache();
	_update_draw_main_gutter();
	_update_line_number_gutter_width();
	set_gutter_width(fold_gutter, int(get_line_height() / FOLD_GUTTER_HEIGHT_DIVISOR));
}

void CodeEdit::_forget_completion_accessibility_elements() {
	code_completion_ac_items.clear();
	code_completion_ac_items.resize_initialized(code_completion_options.size());
	code_completion_ac_scroll_element = RID();
	code_completion_ac_root_element = RID();
}

void CodeEdit::_draw_guidelines() {
	if (line_length_guideline_columns.is_empty()) {
		return;
	}

	RID ci = get_canvas_item();
	const Size2 size = get_size();
	const bool rtl = is_layout_rtl();

	Ref<StyleBox> style = is_editable() ? theme_cache.style_normal : theme_cache.style_readonly;
	const int xmargin_beg = style->get_margin(SIDE_LEFT) + get_total_gutter_width();
	const int xmargin_end = size.width - style->get_margin(SIDE_RIGHT) - (is_drawing_minimap() ? get_minimap_width() : 0);

	for (int i = 0; i < line_length_guideline_columns.size(); i++) {
		const int column_pos = theme_cache.font->get_string_size(String("0").repeat((int)line_length_guideline_columns[i]), HORIZONTAL_ALIGNMENT_LEFT, -1, theme_cache.font_size).x;
		const int xoffset = xmargin_beg + column_pos - get_h_scroll();
		if (xoffset > xmargin_beg && xoffset < xmargin_end) {
			Color guideline_color = (i == 0) ? theme_cache.line_length_guideline_color : theme_cache.line_length_guideline_color * Color(1, 1, 1, 0.6);
			if (rtl) {
				RenderingSystem::get_singleton()->canvas_item_add_line(ci, Point2(size.width - xoffset, 0), Point2(size.width - xoffset, size.height), guideline_color);
				continue;
			}
			RenderingSystem::get_singleton()->canvas_item_add_line(ci, Point2(xoffset, 0), Point2(xoffset, size.height), guideline_color);
		}
	}
}

/* General overrides */
Control::CursorShape CodeEdit::get_cursor_shape(const Point2 &in_pos_arg) const {
	if (!symbol_lookup_word.is_empty()) {
		return CURSOR_POINTING_HAND;
	}

	if (is_dragging_cursor()) {
		return TextEdit::get_cursor_shape(in_pos_arg);
	}

	if ((code_completion_active && code_completion_rect.has_point(in_pos_arg)) || (!is_editable() && (!is_selecting_enabled() || get_line_count() == 0))) {
		return CURSOR_ARROW;
	}

	if (code_completion_active && code_completion_scroll_rect.has_point(in_pos_arg)) {
		return CURSOR_ARROW;
	}

	const Point2i line_column = get_line_column_at_pos(in_pos_arg, false);
	if (_is_over_folded_eol_icon(line_column.y, line_column.x, in_pos_arg.x)) {
		return CURSOR_POINTING_HAND;
	}

	return TextEdit::get_cursor_shape(in_pos_arg);
}

void CodeEdit::_unhide_carets() {
	// Unfold caret and selection origin.
	for (int i = 0; i < get_caret_count(); i++) {
		if (_is_line_hidden(get_caret_line(i))) {
			unfold_line(get_caret_line(i));
		}
		if (has_selection(i) && _is_line_hidden(get_selection_origin_line(i))) {
			unfold_line(get_selection_origin_line(i));
		}
	}
}

/* Text manipulation */

// Overridable actions
void CodeEdit::_handle_unicode_input_internal(const uint32_t in_unicode, int in_caret) {
	const char32_t typed_chars[2] = { (char32_t)in_unicode, 0 };
	const String typed(typed_chars);

	ActionScope scope(this, EditAction::ACTION_TYPING);
	for (int i = 0; i < get_caret_count(); i++) {
		if (!_is_caret_skipped(in_caret, i)) {
			_type_at_caret(i, typed);
		}
	}
}

void CodeEdit::_type_at_caret(int in_caret, const String &in_typed) {
	const bool had_selection = has_selection(in_caret);
	const String selected_text = had_selection ? get_selected_text(in_caret) : String();

	if (had_selection) {
		delete_selection(in_caret);
	} else if (is_overtype_mode_enabled()) {
		_remove_character_after_caret(in_caret);
	}

	if (!auto_brace_completion_enabled) {
		insert_text_at_caret(in_typed, in_caret);
	} else if (had_selection) {
		_type_over_selection(in_caret, in_typed, selected_text);
	} else {
		_type_with_brace_completion(in_caret, in_typed);
	}
}

void CodeEdit::_remove_character_after_caret(int in_caret) {
	const int line = get_caret_line(in_caret);
	const int column = get_caret_column(in_caret);
	// At the end of the line there is no character to overwrite.
	if (column < get_line(line).length()) {
		remove_text(line, column, line, column + 1);
	}
}

void CodeEdit::_type_over_selection(int in_caret, const String &in_typed, const String &in_selected_text) {
	insert_text_at_caret(in_typed, in_caret);

	// A key that opens a pair wraps the old selection. Any other key replaces it.
	const String close_key = get_auto_brace_completion_close_key(in_typed);
	if (close_key.is_empty()) {
		return;
	}
	insert_text_at_caret(in_selected_text + close_key, in_caret);
	// One column back puts the caret before a one-character close key.
	set_caret_column(get_caret_column(in_caret) - 1, in_caret == 0, in_caret);
}

void CodeEdit::_type_with_brace_completion(int in_caret, const String &in_typed) {
	const int line = get_caret_line(in_caret);
	const int column = get_caret_column(in_caret);
	const String line_text = get_line(line);

	const int close_pair = column < line_text.length() ? _get_auto_brace_pair_close_at_pos(line, column) : -1;

	// A quote after a word is an apostrophe or the end of a string, and a key before a word has
	// nothing to wrap. Neither gets a pair.
	const bool after_word = column > 0 && !is_symbol(line_text[column - 1]);
	const bool before_word = column < line_text.length() && !is_symbol(line_text[column]);
	const bool plain_key = (after_word && close_pair == -1 && has_string_delimiter(in_typed)) || before_word;

	// A close key is made of symbols, so a plain key never stands before one.
	if (close_pair != -1 && auto_brace_completion_pairs[close_pair].close_key[0] == in_typed[0]) {
		// Typing a close key that is already there steps over it.
		set_caret_column(column + auto_brace_completion_pairs[close_pair].close_key.length(), in_caret == 0, in_caret);
		return;
	}

	// Decided before the key goes in, because the delimiter cache describes the old text.
	const bool completes_pair = !plain_key && is_in_comment(line, column) == -1 && (is_in_string(line, column) == -1 || !has_string_delimiter(in_typed));

	insert_text_at_caret(in_typed, in_caret);
	if (completes_pair) {
		const int open_pair = _get_auto_brace_pair_open_at_pos(line, column + 1);
		if (open_pair != -1) {
			insert_text_at_caret(auto_brace_completion_pairs[open_pair].close_key, in_caret);
		}
	}
	set_caret_column(column + 1, in_caret == 0, in_caret);
}

void CodeEdit::_backspace_internal(int in_caret) {
	if (!is_editable()) {
		return;
	}

	if (has_selection(in_caret)) {
		delete_selection(in_caret);
		return;
	}

	EditScope scope(this);
	for (int i = 0; i < get_caret_count(); i++) {
		if (!_is_caret_skipped(in_caret, i)) {
			_backspace_at_caret(i);
		}
	}
}

void CodeEdit::_backspace_at_caret(int in_caret) {
	// The start of the document has nothing before it.
	if (get_caret_line(in_caret) == 0 && get_caret_column(in_caret) == 0) {
		return;
	}

	const BackspaceSpan span = _get_backspace_span(in_caret);
	// Joining two lines reveals the upper one, so the caret does not end up on a hidden line.
	if (span.from_line != span.to_line && _is_line_hidden(span.from_line)) {
		unfold_line(span.from_line);
	}

	remove_text(span.from_line, span.from_column, span.to_line, span.to_column);
	set_caret_line(span.from_line, false, true, -1, in_caret);
	set_caret_column(span.from_column, in_caret == 0, in_caret);
}

CodeEdit::BackspaceSpan CodeEdit::_get_backspace_span(int in_caret) const {
	BackspaceSpan span;
	span.to_line = get_caret_line(in_caret);
	span.to_column = get_caret_column(in_caret);

	if (span.to_column == 0) {
		// At the start of a line, backspace joins it to the line above.
		span.from_line = span.to_line - 1;
		span.from_column = get_line(span.from_line).length();
		return span;
	}

	span.from_line = span.to_line;
	if (is_caret_mid_grapheme_enabled() || !is_backspace_deletes_composite_character_enabled()) {
		span.from_column = span.to_column - 1;
	} else {
		span.from_column = get_previous_composite_character_column(span.to_line, span.to_column);
	}

	if (auto_brace_completion_enabled) {
		const int open_pair = _get_auto_brace_pair_open_at_pos(span.to_line, span.to_column);
		if (open_pair != -1) {
			// Deleting an open key also deletes the close key right after the caret.
			const BracePair &pair = auto_brace_completion_pairs[open_pair];
			span.from_column = span.to_column - pair.open_key.length();
			if (_get_auto_brace_pair_close_at_pos(span.to_line, span.to_column) == open_pair) {
				span.to_column += pair.close_key.length();
			}
		}
	}

	// Space indentation steps back to the previous indent stop, as one tab would.
	if (indent_using_spaces && get_first_non_whitespace_column(span.to_line) >= span.to_column) {
		span.from_column = span.to_column - _calculate_spaces_till_next_left_indent(span.to_column);
	}
	return span;
}

void CodeEdit::_cut_internal(int in_caret) {
	// Overridden to unfold lines.
	_copy_internal(in_caret);

	if (!is_editable()) {
		return;
	}

	if (has_selection(in_caret)) {
		delete_selection(in_caret);
		return;
	}
	if (!is_empty_selection_clipboard_enabled()) {
		return;
	}
	if (in_caret == -1) {
		delete_lines();
	} else {
		unfold_line(get_caret_line(in_caret));
		remove_line_at(get_caret_line(in_caret));
	}
}

/* Indent management */
void CodeEdit::set_indent_size(const int in_size_arg) {
	RETURN_IF_MSG(in_size_arg <= 0, "Indend size must be greater than 0.");
	if (indent_size == in_size_arg) {
		return;
	}

	indent_size = in_size_arg;
	if (indent_using_spaces) {
		indent_text = String(" ").repeat(in_size_arg);
	} else {
		indent_text = "\t";
	}
	set_tab_size(in_size_arg);
}

int CodeEdit::get_indent_size() const {
	return indent_size;
}

void CodeEdit::set_indent_using_spaces(const bool in_use_spaces) {
	indent_using_spaces = in_use_spaces;
	if (indent_using_spaces) {
		indent_text = String(" ").repeat(indent_size);
	} else {
		indent_text = "\t";
	}
}

bool CodeEdit::is_indent_using_spaces() const {
	return indent_using_spaces;
}

void CodeEdit::set_auto_indent_enabled(bool in_enabled) {
	auto_indent = in_enabled;
}

bool CodeEdit::is_auto_indent_enabled() const {
	return auto_indent;
}

void CodeEdit::set_auto_indent_prefixes(const TypedArray<String> &in_prefixes) {
	auto_indent_prefixes.clear();
	for (int i = 0; i < in_prefixes.size(); i++) {
		const String prefix = in_prefixes[i];
		auto_indent_prefixes.insert(prefix[0]);
	}
}

TypedArray<String> CodeEdit::get_auto_indent_prefixes() const {
	TypedArray<String> prefixes;
	for (const char32_t &E : auto_indent_prefixes) {
		prefixes.push_back(String::chr(E));
	}
	return prefixes;
}

void CodeEdit::do_indent() {
	if (!is_editable()) {
		return;
	}

	if (has_selection()) {
		indent_lines();
		return;
	}

	if (!indent_using_spaces) {
		insert_text_at_caret("\t");
		return;
	}

	// Each caret moves to the next multiple of the indent size.
	EditScope scope(this);
	for (int caret = 0; caret < get_caret_count(); caret++) {
		if (!multicaret_edit_ignore_caret(caret)) {
			insert_text_at_caret(String(" ").repeat(_calculate_spaces_till_next_right_indent(get_caret_column(caret))), caret);
		}
	}
}

String CodeEdit::_get_indent_step(int in_line) const {
	if (!indent_using_spaces) {
		return "\t";
	}
	return String(" ").repeat(_calculate_spaces_till_next_right_indent(get_first_non_whitespace_column(in_line)));
}

void CodeEdit::indent_lines() {
	if (!is_editable()) {
		return;
	}

	EditScope scope(this);
	for (const Point2i &range : get_line_ranges_from_carets()) {
		for (int line = range.x; line <= range.y; line++) {
			// Empty lines stay empty.
			if (!get_line(line).is_empty()) {
				insert_text(_get_indent_step(line), line, 0, false);
			}
		}
	}
}

int CodeEdit::_get_unindent_width(int in_line) const {
	const String line_text = get_line(in_line);
	if (line_text.begins_with("\t")) {
		return 1;
	}
	if (line_text.begins_with(" ")) {
		// Remove only enough spaces to align the text to the previous multiple of the indent size.
		return _calculate_spaces_till_next_left_indent(get_first_non_whitespace_column(in_line));
	}
	return 0;
}

void CodeEdit::unindent_lines() {
	if (!is_editable()) {
		return;
	}

	EditScope scope(this);
	for (const Point2i &range : get_line_ranges_from_carets()) {
		for (int line = range.x; line <= range.y; line++) {
			const int width = _get_unindent_width(line);
			if (width > 0) {
				remove_text(line, 0, line, width);
			}
		}
	}
}

String CodeEdit::_space_groups_to_tabs(const String &in_leading) const {
	String converted;
	int pending_spaces = 0;
	for (int i = 0; i < in_leading.length(); i++) {
		if (in_leading[i] == '\t') {
			// Spaces that do not fill a group are kept as they are.
			converted += String(" ").repeat(pending_spaces) + "\t";
			pending_spaces = 0;
			continue;
		}
		pending_spaces++;
		if (pending_spaces == indent_size) {
			converted += indent_text;
			pending_spaces = 0;
		}
	}
	return converted + String(" ").repeat(pending_spaces);
}

String CodeEdit::_convert_leading_indent(const String &in_line) const {
	int leading_end = 0;
	while (leading_end < in_line.length() && (in_line[leading_end] == ' ' || in_line[leading_end] == '\t')) {
		leading_end++;
	}

	const String leading = in_line.left(leading_end);
	const String converted = indent_using_spaces ? leading.replace("\t", indent_text) : _space_groups_to_tabs(leading);
	return converted + in_line.substr(leading_end);
}

void CodeEdit::convert_indent(int in_from_line, int in_to_line) {
	if (!is_editable()) {
		return;
	}

	in_from_line = MAX(in_from_line, 0);
	if (in_to_line < 0) {
		in_to_line = get_line_count() - 1;
	}
	RETURN_IF(in_from_line >= get_line_count());
	RETURN_IF(in_to_line >= get_line_count());
	RETURN_IF(in_to_line < in_from_line);

	// Lines inside a string keep their text. Changes are collected first so that nothing is
	// touched, not even the undo history, when no line needs converting.
	struct LineChange {
		int line;
		String text;
	};
	Vector<LineChange> changes;
	for (int line = in_from_line; line <= in_to_line; line++) {
		const String line_text = get_line(line);
		if (line_text.is_empty() || is_in_string(line) != -1) {
			continue;
		}
		const String converted = _convert_leading_indent(line_text);
		if (converted != line_text) {
			changes.push_back({ line, converted });
		}
	}
	if (changes.is_empty()) {
		return;
	}

	EditScope scope(this);
	for (const LineChange &change : changes) {
		// Setting the whole line keeps the carets at the same visual position.
		set_line(change.line, change.text);
	}
	merge_overlapping_carets();
}

int CodeEdit::_calculate_spaces_till_next_left_indent(int in_column) const {
	int spaces_till_indent = in_column % indent_size;
	if (spaces_till_indent == 0) {
		spaces_till_indent = indent_size;
	}
	return spaces_till_indent;
}

int CodeEdit::_calculate_spaces_till_next_right_indent(int in_column) const {
	return indent_size - in_column % indent_size;
}

CodeEdit::LeadingIndent CodeEdit::_read_leading_indent(const String &in_line, int in_column_limit) const {
	LeadingIndent indent;
	int pending_spaces = 0;
	for (; indent.end_column < in_column_limit; indent.end_column++) {
		const char32_t chr = in_line[indent.end_column];
		if (chr == '\t') {
			indent.text += indent_text;
			pending_spaces = 0;
		} else if (chr == ' ') {
			// A full group of spaces counts as one indent level. A partial group is dropped.
			pending_spaces++;
			if (pending_spaces == indent_size) {
				indent.text += indent_text;
				pending_spaces = 0;
			}
		} else {
			break;
		}
	}
	return indent;
}

int CodeEdit::_find_trailing_indent_prefix(int in_line, int in_from_column, int in_to_column) const {
	if (!auto_indent || in_to_column <= 0 || is_in_comment(in_line) != -1) {
		return -1;
	}

	const String line = get_line(in_line);
	int prefix = -1;
	for (int column = in_from_column; column < in_to_column; column++) {
		const char32_t chr = line[column];
		if (auto_indent_prefixes.has(chr) && is_in_comment(in_line, column) == -1) {
			prefix = chr;
			continue;
		}

		// Whitespace and comments may follow the prefix. The comment test looks one column ahead
		// so that the comment's own start key does not cancel the prefix.
		if (prefix != -1 && !is_whitespace(chr) && is_in_comment(in_line, column + 1) == -1) {
			prefix = -1;
		}
	}
	return prefix;
}

void CodeEdit::_insert_new_line_text(int in_caret, const String &in_text, bool in_split_current_line, bool in_above) {
	if (in_split_current_line) {
		insert_text_at_caret(in_text, in_caret);
		return;
	}

	const int caret_line = get_caret_line(in_caret);
	insert_text(in_text, caret_line, in_above ? 0 : get_line(caret_line).length(), in_above, in_above);
	deselect(in_caret);
	set_caret_line(in_above ? caret_line : caret_line + 1, false, true, -1, in_caret);
	set_caret_column(get_line(get_caret_line(in_caret)).length(), in_caret == 0, in_caret);
}

void CodeEdit::_start_new_line_at_caret(int in_caret, bool in_split_current_line, bool in_above) {
	const int caret_line = get_caret_line(in_caret);
	const String line = get_line(caret_line);
	// Without a split the new line follows the whole line, so its indentation comes from the whole line.
	const int scan_end = in_split_current_line ? get_caret_column(in_caret) : line.length();

	const LeadingIndent leading = _read_leading_indent(line, scan_end);
	String new_text = in_above ? leading.text + "\n" : "\n" + leading.text;

	if (is_line_folded(caret_line)) {
		unfold_line(caret_line);
	}

	// A line that ends in an indent prefix such as ':' gets one more level. When a closing key
	// such as '}' follows the caret, it moves to its own line below the indented one. Without a
	// split the scan ends at the line end, so no key can follow.
	bool caret_goes_inside = false;
	const int prefix = in_above ? -1 : _find_trailing_indent_prefix(caret_line, leading.end_column, scan_end);
	if (prefix != -1) {
		new_text += indent_text;

		const String closing_key = get_auto_brace_completion_close_key(String::chr(prefix));
		if (!closing_key.is_empty() && line.find(closing_key, scan_end) == scan_end) {
			caret_goes_inside = true;
			new_text += "\n" + leading.text;
		}
	}

	_insert_new_line_text(in_caret, new_text, in_split_current_line, in_above);
	if (caret_goes_inside) {
		set_caret_line(get_caret_line(in_caret) - 1, false, true, 0, in_caret);
		set_caret_column(get_line(get_caret_line(in_caret)).length(), in_caret == 0, in_caret);
	}
}

void CodeEdit::_new_line(bool in_split_current_line, bool in_above) {
	if (!is_editable()) {
		return;
	}
	_reset_caret_blink_timer();

	EditScope scope(this);
	for (int i = 0; i < get_caret_count(); i++) {
		if (!multicaret_edit_ignore_caret(i)) {
			_start_new_line_at_caret(i, in_split_current_line, in_above);
		}
	}
}

/* Auto brace completion */
void CodeEdit::set_auto_brace_completion_enabled(bool in_enabled) {
	auto_brace_completion_enabled = in_enabled;
}

bool CodeEdit::is_auto_brace_completion_enabled() const {
	return auto_brace_completion_enabled;
}

void CodeEdit::set_highlight_matching_braces_enabled(bool in_enabled) {
	highlight_matching_braces_enabled = in_enabled;
	queue_redraw();
}

bool CodeEdit::is_highlight_matching_braces_enabled() const {
	return highlight_matching_braces_enabled;
}

void CodeEdit::add_auto_brace_completion_pair(const String &in_open_key, const String &in_close_key) {
	RETURN_IF_MSG(in_open_key.is_empty(), "auto brace completion open key cannot be empty");
	RETURN_IF_MSG(in_close_key.is_empty(), "auto brace completion close key cannot be empty");

	for (int i = 0; i < in_open_key.length(); i++) {
		RETURN_IF_MSG(!is_symbol(in_open_key[i]), "auto brace completion open key must be a symbol");
	}
	for (int i = 0; i < in_close_key.length(); i++) {
		RETURN_IF_MSG(!is_symbol(in_close_key[i]), "auto brace completion close key must be a symbol");
	}

	int at = 0;
	for (int i = 0; i < auto_brace_completion_pairs.size(); i++) {
		RETURN_IF_MSG(auto_brace_completion_pairs[i].open_key == in_open_key, "auto brace completion open key '" + in_open_key + "' already exists.");
		if (in_open_key.length() < auto_brace_completion_pairs[i].open_key.length()) {
			at++;
		}
	}

	BracePair brace_pair;
	brace_pair.open_key = in_open_key;
	brace_pair.close_key = in_close_key;
	auto_brace_completion_pairs.insert(at, brace_pair);
}

void CodeEdit::set_auto_brace_completion_pairs(const Dictionary &in_auto_brace_completion_pairs) {
	auto_brace_completion_pairs.clear();

	for (const KeyValue<Variant, Variant> &kv : in_auto_brace_completion_pairs) {
		add_auto_brace_completion_pair(kv.key, kv.value);
	}
}

Dictionary CodeEdit::get_auto_brace_completion_pairs() const {
	Dictionary brace_pairs;
	for (int i = 0; i < auto_brace_completion_pairs.size(); i++) {
		brace_pairs[auto_brace_completion_pairs[i].open_key] = auto_brace_completion_pairs[i].close_key;
	}
	return brace_pairs;
}

bool CodeEdit::has_auto_brace_completion_open_key(const String &in_open_key) const {
	for (int i = 0; i < auto_brace_completion_pairs.size(); i++) {
		if (auto_brace_completion_pairs[i].open_key == in_open_key) {
			return true;
		}
	}
	return false;
}

bool CodeEdit::has_auto_brace_completion_close_key(const String &in_close_key) const {
	for (int i = 0; i < auto_brace_completion_pairs.size(); i++) {
		if (auto_brace_completion_pairs[i].close_key == in_close_key) {
			return true;
		}
	}
	return false;
}

String CodeEdit::get_auto_brace_completion_close_key(const String &in_open_key) const {
	for (int i = 0; i < auto_brace_completion_pairs.size(); i++) {
		if (auto_brace_completion_pairs[i].open_key == in_open_key) {
			return auto_brace_completion_pairs[i].close_key;
		}
	}
	return String();
}

/* Main Gutter */
void CodeEdit::_update_draw_main_gutter() {
	set_gutter_draw(main_gutter, draw_breakpoints || draw_bookmarks || draw_executing_lines);
	int main_gutter_width = get_line_height() / (_is_bookmark_only() ? 2 : 1);
	set_gutter_width(main_gutter, main_gutter_width);
}

void CodeEdit::set_draw_breakpoints_gutter(bool in_draw) {
	draw_breakpoints = in_draw;
	set_gutter_clickable(main_gutter, in_draw);
	_update_draw_main_gutter();
}

bool CodeEdit::is_drawing_breakpoints_gutter() const {
	return draw_breakpoints;
}

void CodeEdit::set_draw_bookmarks_gutter(bool in_draw) {
	draw_bookmarks = in_draw;
	_update_draw_main_gutter();
}

bool CodeEdit::is_drawing_bookmarks_gutter() const {
	return draw_bookmarks;
}

void CodeEdit::set_draw_executing_lines_gutter(bool in_draw) {
	draw_executing_lines = in_draw;
	_update_draw_main_gutter();
}

bool CodeEdit::is_drawing_executing_lines_gutter() const {
	return draw_executing_lines;
}

void CodeEdit::_main_gutter_draw_callback(int in_line, int in_gutter, const Rect2 &in_region_arg) {
	bool hovering = get_hovered_gutter() == Vector2i(main_gutter, in_line);
	RID ci = get_text_canvas_item();
	if (draw_breakpoints && theme_cache.breakpoint_icon.is_valid()) {
		bool breakpointed = is_line_breakpointed(in_line);
		bool shift_pressed = Input::get_singleton()->is_key_pressed(Key::SHIFT);

		if (breakpointed || (hovering && !is_dragging_cursor() && !shift_pressed)) {
			int padding = in_region_arg.size.x / 6;

			Color use_color = theme_cache.breakpoint_color;
			if (hovering && !shift_pressed) {
				use_color = breakpointed ? use_color.lightened(0.3) : use_color.darkened(0.5);
			}
			Rect2 icon_region = in_region_arg;
			icon_region.position += Point2(padding, padding);
			icon_region.size -= Point2(padding, padding) * 2;
			theme_cache.breakpoint_icon->draw_rect(ci, icon_region, false, use_color);
		}
	}

	if (draw_bookmarks && theme_cache.bookmark_icon.is_valid()) {
		bool bookmarked = is_line_bookmarked(in_line);
		bool shift_pressed = Input::get_singleton()->is_key_pressed(Key::SHIFT);

		if (bookmarked || (hovering && !is_dragging_cursor() && shift_pressed)) {
			int horizontal_padding = in_region_arg.size.x / (_is_bookmark_only() ? 8 : 2);
			int vertical_padding = in_region_arg.size.y / 4;

			Color use_color = theme_cache.bookmark_color;
			if (hovering && shift_pressed) {
				use_color = bookmarked ? use_color.lightened(0.3) : use_color.darkened(0.5);
			}
			Rect2 icon_region = in_region_arg;
			icon_region.position += Point2(horizontal_padding, 0);
			icon_region.size -= Point2(horizontal_padding * 1.1, vertical_padding);
			theme_cache.bookmark_icon->draw_rect(ci, icon_region, false, use_color);
		}
	}

	if (draw_executing_lines && is_line_executing(in_line) && theme_cache.executing_line_icon.is_valid()) {
		int horizontal_padding = in_region_arg.size.x / 10;
		int vertical_padding = in_region_arg.size.y / 4;

		Rect2 icon_region = in_region_arg;
		icon_region.position += Point2(horizontal_padding, vertical_padding);
		icon_region.size -= Point2(horizontal_padding, vertical_padding) * 2;
		theme_cache.executing_line_icon->draw_rect(ci, icon_region, false, theme_cache.executing_line_color);
	}
}

// Breakpoints
void CodeEdit::set_line_as_breakpoint(int in_line, bool in_breakpointed) {
	RETURN_IF_BAD_INDEX(in_line, get_line_count());

	int mask = get_line_gutter_metadata(in_line, main_gutter);
	set_line_gutter_metadata(in_line, main_gutter, in_breakpointed ? mask | MAIN_GUTTER_BREAKPOINT : mask & ~MAIN_GUTTER_BREAKPOINT);
	if (in_breakpointed) {
		breakpointed_lines[in_line] = true;
	} else if (breakpointed_lines.has(in_line)) {
		breakpointed_lines.erase(in_line);
	}
	emit_signal(CACHED_NAME("breakpoint_toggled"), in_line);
	queue_redraw();
}

bool CodeEdit::is_line_breakpointed(int in_line) const {
	return (int)get_line_gutter_metadata(in_line, main_gutter) & MAIN_GUTTER_BREAKPOINT;
}

void CodeEdit::clear_breakpointed_lines() {
	for (int i = 0; i < get_line_count(); i++) {
		if (is_line_breakpointed(i)) {
			set_line_as_breakpoint(i, false);
		}
	}
}

PackedInt32Array CodeEdit::get_breakpointed_lines() const {
	PackedInt32Array ret;
	for (int i = 0; i < get_line_count(); i++) {
		if (is_line_breakpointed(i)) {
			ret.append(i);
		}
	}
	return ret;
}

// Bookmarks
void CodeEdit::set_line_as_bookmarked(int in_line, bool in_bookmarked) {
	int mask = get_line_gutter_metadata(in_line, main_gutter);
	set_line_gutter_metadata(in_line, main_gutter, in_bookmarked ? mask | MAIN_GUTTER_BOOKMARK : mask & ~MAIN_GUTTER_BOOKMARK);
	queue_redraw();
}

bool CodeEdit::is_line_bookmarked(int in_line) const {
	return (int)get_line_gutter_metadata(in_line, main_gutter) & MAIN_GUTTER_BOOKMARK;
}

void CodeEdit::clear_bookmarked_lines() {
	for (int i = 0; i < get_line_count(); i++) {
		if (is_line_bookmarked(i)) {
			set_line_as_bookmarked(i, false);
		}
	}
}

PackedInt32Array CodeEdit::get_bookmarked_lines() const {
	PackedInt32Array ret;
	for (int i = 0; i < get_line_count(); i++) {
		if (is_line_bookmarked(i)) {
			ret.append(i);
		}
	}
	return ret;
}

// Executing lines
void CodeEdit::set_line_as_executing(int in_line, bool in_executing) {
	int mask = get_line_gutter_metadata(in_line, main_gutter);
	set_line_gutter_metadata(in_line, main_gutter, in_executing ? mask | MAIN_GUTTER_EXECUTING : mask & ~MAIN_GUTTER_EXECUTING);
	queue_redraw();
}

bool CodeEdit::is_line_executing(int in_line) const {
	return (int)get_line_gutter_metadata(in_line, main_gutter) & MAIN_GUTTER_EXECUTING;
}

void CodeEdit::clear_executing_lines() {
	for (int i = 0; i < get_line_count(); i++) {
		if (is_line_executing(i)) {
			set_line_as_executing(i, false);
		}
	}
}

PackedInt32Array CodeEdit::get_executing_lines() const {
	PackedInt32Array ret;
	for (int i = 0; i < get_line_count(); i++) {
		if (is_line_executing(i)) {
			ret.append(i);
		}
	}
	return ret;
}

/* Line numbers */
void CodeEdit::set_draw_line_numbers(bool in_draw) {
	set_gutter_draw(line_number_gutter, in_draw);
}

bool CodeEdit::is_draw_line_numbers_enabled() const {
	return is_gutter_drawn(line_number_gutter);
}

void CodeEdit::set_line_numbers_zero_padded(bool in_zero_padded) {
	String new_line_number_padding = in_zero_padded ? "0" : " ";
	if (line_number_padding == new_line_number_padding) {
		return;
	}

	line_number_padding = new_line_number_padding;
	_clear_line_number_text_cache();
	queue_redraw();
}

bool CodeEdit::is_line_numbers_zero_padded() const {
	return line_number_padding == "0";
}

void CodeEdit::set_line_numbers_min_digits(int in_count) {
	if (line_numbers_min_digits == in_count) {
		return;
	}
	line_numbers_min_digits = in_count;

	const int digits = _count_line_number_digits();
	if (digits == line_number_digits) {
		return;
	}
	line_number_digits = digits;
	_clear_line_number_text_cache();
	_update_line_number_gutter_width();
	queue_redraw();
}

int CodeEdit::get_line_numbers_min_digits() const {
	return line_numbers_min_digits;
}

void CodeEdit::_line_number_draw_callback(int in_line, int in_gutter, const Rect2 &in_region_arg) {
	if (!Rect2(Vector2(0, 0), get_size()).intersects(in_region_arg)) {
		return;
	}

	bool rtl = is_layout_rtl();
	HashMap<int, RID>::Iterator E = line_number_text_cache.find(in_line);
	RID text_rid;
	if (E) {
		text_rid = E->value;
	} else {
		const String &lang = _get_locale();
		String fc = String::num_int64(in_line + 1).lpad(line_number_digits, line_number_padding);
		if (is_localizing_numeral_system()) {
			fc = TranslationSystem::get_singleton()->format_number(fc, lang);
		}

		text_rid = TS->create_shaped_text();
		if (theme_cache.font.is_valid()) {
			TS->shaped_text_add_string(text_rid, fc, theme_cache.font->get_rids(), theme_cache.font_size, theme_cache.font->get_opentype_features(), lang);
		}
		line_number_text_cache.insert(in_line, text_rid);
	}

	Size2 text_size = TS->shaped_text_get_size(text_rid);
	Point2 ofs = in_region_arg.get_center() - text_size / 2;
	ofs.y += TS->shaped_text_get_ascent(text_rid);

	if (rtl) {
		ofs.x = in_region_arg.get_end().x - text_size.width;
	} else {
		ofs.x = in_region_arg.position.x;
	}

	Color number_color = get_line_gutter_item_color(in_line, line_number_gutter);
	if (number_color == Color(1, 1, 1)) {
		number_color = theme_cache.line_number_color;
	}

	TS->shaped_text_draw(text_rid, get_text_canvas_item(), ofs, -1, -1, number_color);
}

void CodeEdit::_clear_line_number_text_cache() {
	for (const KeyValue<int, RID> &KV : line_number_text_cache) {
		TS->free_rid(KV.value);
	}
	line_number_text_cache.clear();
}

int CodeEdit::_count_line_number_digits() const {
	return MAX(line_numbers_min_digits, std::log10(get_line_count()) + 1);
}

void CodeEdit::_update_line_number_digits() {
	const int digits = _count_line_number_digits();
	if (digits != line_number_digits) {
		_clear_line_number_text_cache();
	}
	line_number_digits = digits;
	_update_line_number_gutter_width();
}

void CodeEdit::_update_line_number_gutter_width() {
	int width_in_chars = line_number_digits + (!is_drawing_fold_gutter() ? 1 : 0); // Extra padding if there is no fold gutter.
	set_gutter_width(line_number_gutter, width_in_chars * theme_cache.font->get_char_size('0', theme_cache.font_size).width);
}

/* Fold Gutter */
void CodeEdit::set_draw_fold_gutter(bool in_draw) {
	set_gutter_draw(fold_gutter, in_draw);
	_update_line_number_gutter_width();
}

bool CodeEdit::is_drawing_fold_gutter() const {
	return is_gutter_drawn(fold_gutter);
}

void CodeEdit::_fold_gutter_draw_callback(int in_line, int in_gutter, Rect2 in_region_arg) {
	if (!can_fold_line(in_line) && !is_line_folded(in_line)) {
		set_line_gutter_clickable(in_line, fold_gutter, false);
		return;
	}
	set_line_gutter_clickable(in_line, fold_gutter, true);
	RID ci = get_text_canvas_item();

	int horizontal_padding = in_region_arg.size.x / 10;
	int vertical_padding = in_region_arg.size.y / 6;

	in_region_arg.position += Point2(horizontal_padding, vertical_padding);
	in_region_arg.size -= Point2(horizontal_padding, vertical_padding) * 2;

	bool can_fold = can_fold_line(in_line);

	if (is_line_code_region_start(in_line)) {
		Color region_icon_color = theme_cache.folded_code_region_color;
		region_icon_color.a = MAX(region_icon_color.a, 0.4f);
		if (can_fold) {
			theme_cache.can_fold_code_region_icon->draw_rect(ci, in_region_arg, false, region_icon_color);
		} else {
			theme_cache.folded_code_region_icon->draw_rect(ci, in_region_arg, false, region_icon_color);
		}
		return;
	}
	if (can_fold) {
		theme_cache.can_fold_icon->draw_rect(ci, in_region_arg, false, theme_cache.code_folding_color);
		return;
	}
	theme_cache.folded_icon->draw_rect(ci, in_region_arg, false, theme_cache.code_folding_color);
}

/* Line Folding */
void CodeEdit::set_line_folding_enabled(bool in_enabled) {
	line_folding_enabled = in_enabled;
	_set_hiding_enabled(in_enabled);
}

bool CodeEdit::is_line_folding_enabled() const {
	return line_folding_enabled;
}

bool CodeEdit::can_fold_line(int in_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, get_line_count(), false);
	if (!line_folding_enabled) {
		return false;
	}

	if (in_line + 1 >= get_line_count() || get_line(in_line).strip_edges().is_empty()) {
		return false;
	}

	if (_is_line_hidden(in_line) || is_line_folded(in_line)) {
		return false;
	}

	// Check for code region.
	if (is_line_code_region_end(in_line)) {
		return false;
	}
	if (is_line_code_region_start(in_line)) {
		int region_level = 0;
		// Check if there is a valid end region tag.
		for (int next_line = in_line + 1; next_line < get_line_count(); next_line++) {
			if (is_line_code_region_end(next_line)) {
				region_level -= 1;
				if (region_level == -1) {
					return true;
				}
			}
			if (is_line_code_region_start(next_line)) {
				region_level += 1;
			}
		}
		return false;
	}

	/* Check for full multiline line or block strings / comments. */
	int in_comment = is_in_comment(in_line);
	int in_string = (in_comment == -1) ? is_in_string(in_line) : -1;
	if (in_string != -1 || in_comment != -1) {
		if (get_delimiter_start_position(in_line, get_line(in_line).size() - 1).y != in_line) {
			return false;
		}

		int delimiter_end_line = get_delimiter_end_position(in_line, get_line(in_line).size() - 1).y;
		/* No end line, therefore we have a multiline region over the rest of the file. */
		if (delimiter_end_line == -1) {
			return true;
		}
		/* End line is the same therefore we have a block. */
		if (delimiter_end_line == in_line) {
			/* Check we are the start of the block. */
			if (in_line - 1 >= 0) {
				if ((in_string != -1 && is_in_string(in_line - 1) != -1) || (in_comment != -1 && is_in_comment(in_line - 1) != -1 && !is_line_code_region_start(in_line - 1) && !is_line_code_region_end(in_line - 1))) {
					return false;
				}
			}
			/* Check it continues for at least one line. */
			return ((in_string != -1 && is_in_string(in_line + 1) != -1) || (in_comment != -1 && is_in_comment(in_line + 1) != -1 && !is_line_code_region_start(in_line + 1) && !is_line_code_region_end(in_line + 1)));
		}
		return ((in_string != -1 && is_in_string(delimiter_end_line) != -1) || (in_comment != -1 && is_in_comment(delimiter_end_line) != -1));
	}

	/* Otherwise check indent levels. */
	int start_indent = get_indent_level(in_line);
	for (int i = in_line + 1; i < get_line_count(); i++) {
		if (is_in_string(i) != -1 || is_in_comment(i) != -1 || get_line(i).strip_edges().is_empty()) {
			continue;
		}
		return (get_indent_level(i) > start_indent);
	}
	return false;
}

bool CodeEdit::_fold_line(int in_line) {
	RETURN_VALUE_IF_BAD_INDEX(in_line, get_line_count(), false);
	if (!is_line_folding_enabled() || !can_fold_line(in_line)) {
		return false;
	}

	/* Find the last line to be hidden. */
	const int line_count = get_line_count() - 1;
	int end_line = line_count;

	// Fold code region.
	if (is_line_code_region_start(in_line)) {
		int region_level = 0;
		for (int endregion_line = in_line + 1; endregion_line < get_line_count(); endregion_line++) {
			if (is_line_code_region_start(endregion_line)) {
				region_level += 1;
			}
			if (is_line_code_region_end(endregion_line)) {
				region_level -= 1;
				if (region_level == -1) {
					end_line = endregion_line;
					break;
				}
			}
		}
		set_line_background_color(in_line, theme_cache.folded_code_region_color);
	}

	int in_comment = is_in_comment(in_line);
	int in_string = (in_comment == -1) ? is_in_string(in_line) : -1;
	if (!is_line_code_region_start(in_line)) {
		if (in_string != -1 || in_comment != -1) {
			end_line = get_delimiter_end_position(in_line, get_line(in_line).size() - 1).y;
			// End line is the same therefore we have a block of single line delimiters.
			if (end_line == in_line) {
				for (int i = in_line + 1; i <= line_count; i++) {
					if ((in_string != -1 && is_in_string(i) == -1) || (in_comment != -1 && is_in_comment(i) == -1)) {
						break;
					}
					if (in_comment != -1 && (is_line_code_region_start(i) || is_line_code_region_end(i))) {
						// A code region tag should split a comment block, ending it early.
						break;
					}
					end_line = i;
				}
			}
		} else {
			int start_indent = get_indent_level(in_line);
			for (int i = in_line + 1; i <= line_count; i++) {
				if (get_line(i).strip_edges().is_empty()) {
					continue;
				}
				if (get_indent_level(i) > start_indent) {
					end_line = i;
					continue;
				}
				if (is_in_string(i) == -1 && is_in_comment(i) == -1) {
					break;
				}
			}
		}
	}

	for (int i = in_line + 1; i <= end_line; i++) {
		_set_line_as_hidden(i, true);
	}

	// Collapse any carets in the hidden area.
	collapse_carets(in_line, get_line(in_line).length(), end_line, get_line(end_line).length(), true);

	return true;
}

bool CodeEdit::_unfold_line(int in_line) {
	RETURN_VALUE_IF_BAD_INDEX(in_line, get_line_count(), false);
	if (!is_line_folded(in_line) && !_is_line_hidden(in_line)) {
		return false;
	}

	int fold_start = in_line;
	for (; fold_start > 0; fold_start--) {
		if (is_line_folded(fold_start)) {
			break;
		}
	}
	fold_start = is_line_folded(fold_start) ? fold_start : in_line;

	for (int i = fold_start + 1; i < get_line_count(); i++) {
		if (!_is_line_hidden(i)) {
			break;
		}
		_set_line_as_hidden(i, false);
		if (is_line_code_region_start(i - 1)) {
			set_line_background_color(i - 1, Color(0.0, 0.0, 0.0, 0.0));
		}
	}
	return true;
}

void CodeEdit::fold_all_lines() {
	bool any_line_folded = false;

	for (int i = 0; i < get_line_count(); i++) {
		any_line_folded |= _fold_line(i);
	}

	if (any_line_folded) {
		emit_signal(CACHED_NAME("_fold_line_updated"));
	}
}

void CodeEdit::fold_line(int in_line) {
	bool line_folded = _fold_line(in_line);

	if (line_folded) {
		emit_signal(CACHED_NAME("_fold_line_updated"));
	}
}

void CodeEdit::unfold_all_lines() {
	bool any_line_unfolded = false;

	for (int i = 0; i < get_line_count(); i++) {
		any_line_unfolded |= _unfold_line(i);
	}

	if (any_line_unfolded) {
		emit_signal(CACHED_NAME("_fold_line_updated"));
	}
}

void CodeEdit::unfold_line(int in_line) {
	bool line_unfolded = _unfold_line(in_line);

	if (line_unfolded) {
		emit_signal(CACHED_NAME("_fold_line_updated"));
	}
}

void CodeEdit::toggle_foldable_line(int in_line) {
	RETURN_IF_BAD_INDEX(in_line, get_line_count());
	if (is_line_folded(in_line)) {
		unfold_line(in_line);
		return;
	}
	fold_line(in_line);
}

void CodeEdit::toggle_foldable_lines_at_carets() {
	begin_multicaret_edit();
	int previous_line = -1;
	Vector<int> sorted = get_sorted_carets();
	for (int caret_idx : sorted) {
		if (multicaret_edit_ignore_caret(caret_idx)) {
			continue;
		}
		int line_idx = get_caret_line(caret_idx);
		if (line_idx != previous_line) {
			toggle_foldable_line(line_idx);
			previous_line = line_idx;
		}
	}
	end_multicaret_edit();
}

int CodeEdit::get_folded_line_header(int in_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, get_line_count(), 0);
	// Search for the first non hidden line.
	while (in_line > 0) {
		if (!_is_line_hidden(in_line)) {
			break;
		}
		in_line--;
	}
	return in_line;
}

bool CodeEdit::is_line_folded(int in_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, get_line_count(), false);
	return in_line + 1 < get_line_count() && !_is_line_hidden(in_line) && _is_line_hidden(in_line + 1);
}

TypedArray<int> CodeEdit::get_folded_lines_bind() const {
	TypedArray<int> folded_lines;
	for (int i = 0; i < get_line_count(); i++) {
		if (is_line_folded(i)) {
			folded_lines.push_back(i);
		}
	}
	return folded_lines;
}

PackedInt32Array CodeEdit::get_folded_lines() const {
	PackedInt32Array folded_lines;
	for (int i = 0; i < get_line_count(); i++) {
		if (is_line_folded(i)) {
			folded_lines.push_back(i);
		}
	}
	return folded_lines;
}

/* Code region */
void CodeEdit::create_code_region() {
	if (!has_selection()) {
		return;
	}
	if (code_region_start_string.is_empty()) {
		PRINT_WARNING_ONCE("Cannot create code region without any one line comment delimiters");
		return;
	}
	const String region_name = atr(ETR("New Code Region"));

	EditScope scope(this);
	const Vector<Point2i> ranges = get_line_ranges_from_carets(true, false);

	// Every range gains a start line above it and an end line below it, which shifts the next range by two.
	int line_offset = 0;
	for (const Point2i &range : ranges) {
		const int first = range.x + line_offset;
		const int last = range.y + line_offset;
		insert_text("\n" + code_region_end_string, last, get_line(last).length());
		insert_line_at(first, code_region_start_string + " " + region_name);
		fold_line(first);
		line_offset += 2;
	}

	// Select the name of the first region so that it can be typed over at once.
	remove_secondary_carets();
	const int name_start = code_region_start_string.length() + 1;
	select(ranges[0].x, name_start, ranges[0].x, name_start + region_name.length());
}

String CodeEdit::get_code_region_start_tag() const {
	return code_region_start_tag;
}

String CodeEdit::get_code_region_end_tag() const {
	return code_region_end_tag;
}

void CodeEdit::set_code_region_tags(const String &in_start, const String &in_end_arg) {
	RETURN_IF_MSG(in_start == in_end_arg, "Starting and ending region tags cannot be identical.");
	RETURN_IF_MSG(in_start.is_empty(), "Starting region tag cannot be empty.");
	RETURN_IF_MSG(in_end_arg.is_empty(), "Ending region tag cannot be empty.");
	code_region_start_tag = in_start;
	code_region_end_tag = in_end_arg;
	_update_code_region_tags();
}

bool CodeEdit::is_line_code_region_start(int in_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, get_line_count(), false);
	if (code_region_start_string.is_empty()) {
		return false;
	}
	if (is_in_string(in_line) != -1) {
		return false;
	}
	Vector<String> split = get_line(in_line).strip_edges().split_spaces(1);
	return split.size() > 0 && split[0] == code_region_start_string;
}

bool CodeEdit::is_line_code_region_end(int in_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, get_line_count(), false);
	if (code_region_start_string.is_empty()) {
		return false;
	}
	if (is_in_string(in_line) != -1) {
		return false;
	}
	Vector<String> split = get_line(in_line).strip_edges().split_spaces(1);
	return split.size() > 0 && split[0] == code_region_end_string;
}

/* Delimiters */
// Strings
void CodeEdit::add_string_delimiter(const String &in_start_key, const String &in_end_key, bool in_line_only) {
	_add_delimiter(in_start_key, in_end_key, in_line_only, TYPE_STRING);
}

void CodeEdit::remove_string_delimiter(const String &in_start_key) {
	_remove_delimiter(in_start_key, TYPE_STRING);
}

bool CodeEdit::has_string_delimiter(const String &in_start_key) const {
	return _has_delimiter(in_start_key, TYPE_STRING);
}

void CodeEdit::set_string_delimiters(const TypedArray<String> &in_string_delimiters) {
	_set_delimiters(in_string_delimiters, TYPE_STRING);
}

void CodeEdit::clear_string_delimiters() {
	_clear_delimiters(TYPE_STRING);
}

TypedArray<String> CodeEdit::get_string_delimiters() const {
	return _get_delimiters(TYPE_STRING);
}

int CodeEdit::is_in_string(int in_line, int in_column) const {
	return _is_in_delimiter(in_line, in_column, TYPE_STRING);
}

// Comments
void CodeEdit::add_comment_delimiter(const String &in_start_key, const String &in_end_key, bool in_line_only) {
	_add_delimiter(in_start_key, in_end_key, in_line_only, TYPE_COMMENT);
}

void CodeEdit::remove_comment_delimiter(const String &in_start_key) {
	_remove_delimiter(in_start_key, TYPE_COMMENT);
}

bool CodeEdit::has_comment_delimiter(const String &in_start_key) const {
	return _has_delimiter(in_start_key, TYPE_COMMENT);
}

void CodeEdit::set_comment_delimiters(const TypedArray<String> &in_comment_delimiters) {
	_set_delimiters(in_comment_delimiters, TYPE_COMMENT);
}

void CodeEdit::clear_comment_delimiters() {
	_clear_delimiters(TYPE_COMMENT);
}

TypedArray<String> CodeEdit::get_comment_delimiters() const {
	return _get_delimiters(TYPE_COMMENT);
}

int CodeEdit::is_in_comment(int in_line, int in_column) const {
	return _is_in_delimiter(in_line, in_column, TYPE_COMMENT);
}

String CodeEdit::get_delimiter_start_key(int in_delimiter_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_delimiter_idx, delimiters.size(), "");
	return delimiters[in_delimiter_idx].start_key;
}

String CodeEdit::get_delimiter_end_key(int in_delimiter_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_delimiter_idx, delimiters.size(), "");
	return delimiters[in_delimiter_idx].end_key;
}

Point2 CodeEdit::get_delimiter_start_position(int in_line, int in_column) const {
	if (delimiters.is_empty()) {
		return Point2(-1, -1);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_line, get_line_count(), Point2(-1, -1));
	RETURN_VALUE_IF(in_column - 1 > get_line(in_line).size(), Point2(-1, -1));

	Point2 start_position;
	start_position.y = -1;
	start_position.x = -1;

	bool in_region = _get_line_end_region(in_line - 1) != -1;

	/* Check the keys for this line. */
	for (const KeyValue<int, int> &E : delimiter_cache[in_line]) {
		if (E.key > in_column) {
			break;
		}
		in_region = E.value != -1;
		start_position.x = in_region ? E.key : -1;
	}

	/* Region was found on this line and is not a multiline continuation. */
	int line_length = get_line(in_line).length();
	if (start_position.x != -1 && line_length > 0 && start_position.x != line_length + 1) {
		start_position.y = in_line;
		return start_position;
	}

	/* Not in a region */
	if (!in_region) {
		return start_position;
	}

	/* Region starts on a previous line */
	for (int i = in_line - 1; i >= 0; i--) {
		if (delimiter_cache[i].size() < 1) {
			continue;
		}
		start_position.y = i;
		start_position.x = delimiter_cache[i].back()->key();

		/* Make sure it's not a multiline continuation. */
		line_length = get_line(i).length();
		if (line_length > 0 && start_position.x != line_length + 1) {
			break;
		}
	}
	return start_position;
}

Point2 CodeEdit::get_delimiter_end_position(int in_line, int in_column) const {
	if (delimiters.is_empty()) {
		return Point2(-1, -1);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_line, get_line_count(), Point2(-1, -1));
	RETURN_VALUE_IF(in_column - 1 > get_line(in_line).size(), Point2(-1, -1));

	Point2 end_position;
	end_position.y = -1;
	end_position.x = -1;

	int region = _get_line_end_region(in_line - 1);

	/* Check the keys for this line. */
	for (const KeyValue<int, int> &E : delimiter_cache[in_line]) {
		end_position.x = (E.value == -1) ? E.key : -1;
		if (E.key > in_column) {
			break;
		}
		region = E.value;
	}

	/* Region was found on this line and is not a multiline continuation. */
	if (region != -1 && end_position.x != -1 && (delimiters[region].line_only || end_position.x != get_line(in_line).length() + 1)) {
		end_position.y = in_line;
		return end_position;
	}

	/* Not in a region */
	if (region == -1) {
		end_position.x = -1;
		return end_position;
	}

	/* Region ends on a later line */
	for (int i = in_line + 1; i < get_line_count(); i++) {
		if (delimiter_cache[i].size() < 1 || delimiter_cache[i].front()->value() != -1) {
			continue;
		}
		end_position.x = delimiter_cache[i].front()->key();

		/* Make sure it's not a multiline continuation. */
		if (get_line(i).length() > 0 && end_position.x != get_line(i).length() + 1) {
			end_position.y = i;
			break;
		}
		end_position.x = -1;
	}
	return end_position;
}

/* Code hint */
void CodeEdit::set_code_hint(const String &in_hint) {
	if (code_hint == in_hint) {
		return;
	}
	code_hint = in_hint;
	code_hint_xpos = HINT_UNPLACED;
	queue_redraw();
}

void CodeEdit::set_code_hint_draw_below(bool in_below) {
	if (code_hint_draw_below == in_below) {
		return;
	}
	code_hint_draw_below = in_below;
	queue_redraw();
}

/* Code Completion */
void CodeEdit::set_code_completion_enabled(bool in_enable) {
	code_completion_enabled = in_enable;
}

bool CodeEdit::is_code_completion_enabled() const {
	return code_completion_enabled;
}

void CodeEdit::set_code_completion_prefixes(const TypedArray<String> &in_prefixes) {
	code_completion_prefixes.clear();
	for (int i = 0; i < in_prefixes.size(); i++) {
		const String prefix = in_prefixes[i];

		CONTINUE_IF_MSG(prefix.is_empty(), "Code completion prefix cannot be empty.");
		code_completion_prefixes.insert(prefix[0]);
	}
}

TypedArray<String> CodeEdit::get_code_completion_prefixes() const {
	TypedArray<String> prefixes;
	for (const char32_t &E : code_completion_prefixes) {
		prefixes.push_back(String::chr(E));
	}
	return prefixes;
}

String CodeEdit::get_text_for_code_completion() const {
	StringBuilder completion_text;
	const int text_size = get_line_count();
	for (int i = 0; i < text_size; i++) {
		String line = get_line(i);

		if (i == get_caret_line()) {
			completion_text += line.substr(0, get_caret_column());
			/* Not unicode, represents the caret. */
			completion_text += String::chr(0xFFFF);
			completion_text += line.substr(get_caret_column());
		} else {
			completion_text += line;
		}

		if (i != text_size - 1) {
			completion_text += "\n";
		}
	}
	return completion_text.as_string();
}

void CodeEdit::request_code_completion(bool in_force) {
	if (ORBLIT_VIRTUAL_CALL(_request_code_completion, in_force)) {
		return;
	}

	/* Don't re-query if all existing options are quoted types, eg path, signal. */
	bool ignored = _has_completion_list();
	if (ignored) {
		CodeCompletionKind kind = CodeCompletionKind::KIND_PLAIN_TEXT;
		const CodeCompletionOption *previous_option = nullptr;
		for (int i = 0; i < code_completion_options.size(); i++) {
			const CodeCompletionOption &current_option = code_completion_options[i];
			if (!previous_option) {
				previous_option = &current_option;
				kind = current_option.kind;
			}
			if (previous_option->kind != current_option.kind) {
				ignored = false;
				break;
			}
		}
		ignored = ignored && (kind == CodeCompletionKind::KIND_FILE_PATH || kind == CodeCompletionKind::KIND_ENTITY_PATH || kind == CodeCompletionKind::KIND_SIGNAL);
	}

	if (ignored) {
		return;
	}

	if (in_force) {
		emit_signal(CACHED_NAME("code_completion_requested"));
		return;
	}

	String line = get_line(get_caret_line());
	int ofs = CLAMP(get_caret_column(), 0, line.length());

	if (ofs > 0 && (is_in_string(get_caret_line(), ofs) != -1 || !is_symbol(line[ofs - 1]) || code_completion_prefixes.has(line[ofs - 1]))) {
		emit_signal(CACHED_NAME("code_completion_requested"));
	} else if (ofs > 1 && line[ofs - 1] == ' ' && code_completion_prefixes.has(line[ofs - 2])) {
		emit_signal(CACHED_NAME("code_completion_requested"));
	}
	queue_accessibility_update();
}

void CodeEdit::add_code_completion_option(CodeCompletionKind in_type_arg, const String &in_display_text, const String &in_insert_text, const Color &in_text_color, const Ref<Resource> &in_icon, const Variant &in_value, int in_location) {
	CodeCompletionOption completion_option;
	completion_option.kind = (CodeCompletionKind)in_type_arg;
	completion_option.display = in_display_text;
	completion_option.insert_text = in_insert_text;
	completion_option.font_color = in_text_color;
	completion_option.icon = in_icon;
	completion_option.default_value = in_value;
	completion_option.location = in_location;
	code_completion_option_submitted.push_back(completion_option);
}

void CodeEdit::update_code_completion_options(bool in_forced) {
	code_completion_forced = in_forced;
	code_completion_option_sources = code_completion_option_submitted;
	code_completion_option_submitted.clear();
	code_completion_caret_line = get_caret_line();
	_filter_code_completion_candidates_impl();
}

int CodeEdit::get_code_completion_selected_index() const {
	return (code_completion_active) ? code_completion_current_selected : -1;
}

void CodeEdit::set_code_completion_selected_index(int in_index) {
	if (!code_completion_active) {
		return;
	}
	RETURN_IF_BAD_INDEX(in_index, code_completion_options.size());
	code_completion_current_selected = in_index;
	code_completion_force_item_center = -1;
	code_completion_pan_offset = 0.0f;
	queue_accessibility_update();
	queue_redraw();
}

void CodeEdit::cancel_code_completion() {
	if (!code_completion_active) {
		return;
	}
	code_completion_forced = false;
	code_completion_active = false;
	is_code_completion_drag_started = false;
	queue_accessibility_update();
	queue_redraw();
}

/* Line length guidelines */
void CodeEdit::set_line_length_guidelines(TypedArray<int> in_guideline_columns) {
	line_length_guideline_columns = in_guideline_columns;
	queue_redraw();
}

TypedArray<int> CodeEdit::get_line_length_guidelines() const {
	return line_length_guideline_columns;
}

/* Symbol lookup */
void CodeEdit::set_symbol_lookup_on_click_enabled(bool in_enabled) {
	symbol_lookup_on_click_enabled = in_enabled;
	set_symbol_lookup_word_as_valid(false);
}

bool CodeEdit::is_symbol_lookup_on_click_enabled() const {
	return symbol_lookup_on_click_enabled;
}

String CodeEdit::get_text_for_symbol_lookup() const {
	Point2i mp = get_local_mouse_pos();
	Point2i pos = get_line_column_at_pos(mp, false, false);
	int line = pos.y;
	int col = pos.x;

	if (line == -1) {
		return String();
	}

	return get_text_with_cursor_char(line, col);
}

String CodeEdit::get_text_with_cursor_char(int in_line, int in_column) const {
	const int text_size = get_line_count();
	StringBuilder result;
	for (int i = 0; i < text_size; i++) {
		String line_text = get_line(i);
		if (i == in_line && in_column >= 0 && in_column <= line_text.size()) {
			result += line_text.substr(0, in_column);
			/* Not unicode, represents the cursor. */
			result += String::chr(0xFFFF);
			result += line_text.substr(in_column);
		} else {
			result += line_text;
		}

		if (i != text_size - 1) {
			result += "\n";
		}
	}

	return result.as_string();
}

String CodeEdit::get_lookup_word(int in_line, int in_column) const {
	if (in_line < 0 || in_column < 0) {
		return String();
	}
	if (is_in_string(in_line, in_column) != -1) {
		// Return the string in case it is a path.
		Point2 start_pos = get_delimiter_start_position(in_line, in_column);
		Point2 end_pos = get_delimiter_end_position(in_line, in_column);
		int start_line = start_pos.y;
		int start_column = start_pos.x;
		int end_line = end_pos.y;
		int end_column = end_pos.x;
		if (start_line == end_line && start_column >= 0 && end_column >= 0) {
			return get_line(start_line).substr(start_column, end_column - start_column - 1);
		}
	}
	return get_word(in_line, in_column);
}

void CodeEdit::set_symbol_lookup_word_as_valid(bool in_valid) {
	symbol_lookup_word = in_valid ? symbol_lookup_new_word : "";
	symbol_lookup_new_word = "";
	if (lookup_symbol_word != symbol_lookup_word) {
		_set_symbol_lookup_word(symbol_lookup_word);
	}
}

/* Symbol tooltip */
void CodeEdit::set_symbol_tooltip_on_hover_enabled(bool in_enabled) {
	symbol_tooltip_on_hover_enabled = in_enabled;
	if (!in_enabled) {
		symbol_tooltip_timer->stop();
	}
}

bool CodeEdit::is_symbol_tooltip_on_hover_enabled() const {
	return symbol_tooltip_on_hover_enabled;
}

void CodeEdit::_on_symbol_tooltip_timer_timeout() {
	const int line = symbol_tooltip_pos.y;
	const int column = symbol_tooltip_pos.x;
	bool is_mouse_over_code_completion_popup = code_completion_active && code_completion_rect.has_point(get_local_mouse_position());
	if (line >= 0 && column >= 0 && !symbol_tooltip_word.is_empty() && !Input::get_singleton()->is_anything_pressed() && !is_mouse_over_code_completion_popup) {
		emit_signal(CACHED_NAME("symbol_hovered"), symbol_tooltip_word, line, column);
	}
}

/* Text manipulation */
int CodeEdit::_find_caret_selection_ending_after(int in_line) const {
	for (int caret = 0; caret < get_caret_count(); caret++) {
		if (has_selection(caret) && get_selection_to_column(caret) == 0 && get_selection_to_line(caret) == in_line + 1) {
			return caret;
		}
	}
	return -1;
}

void CodeEdit::_shift_selection_end_line(int in_caret, int in_delta) {
	if (is_caret_after_selection_origin(in_caret)) {
		set_caret_line(get_caret_line(in_caret) + in_delta, false, true, -1, in_caret);
	} else {
		set_selection_origin_line(get_selection_origin_line(in_caret) + in_delta, true, -1, in_caret);
	}
}

void CodeEdit::move_lines_up() {
	EditScope scope(this);

	// Each line of a range swaps places with the line above it.
	for (const Point2i &range : get_line_ranges_from_carets()) {
		if (range.x == 0) {
			continue;
		}
		unfold_line(range.x - 1);
		for (int line = range.x; line <= range.y; line++) {
			unfold_line(line);
			swap_lines(line - 1, line);
		}

		// A selection that ends at column 0 of the next line never included that line, so its
		// end has to follow the moved text.
		const int caret = _find_caret_selection_ending_after(range.y);
		if (caret != -1) {
			_shift_selection_end_line(caret, -1);
		}
	}
	adjust_viewport_to_caret();
}

void CodeEdit::move_lines_down() {
	EditScope scope(this);

	// Ranges touch when the first ends at column 0, so the lowest range moves first.
	Vector<Point2i> ranges = get_line_ranges_from_carets();
	ranges.reverse();
	for (const Point2i &range : ranges) {
		if (range.y == get_line_count() - 1) {
			continue;
		}

		const int caret = _find_caret_selection_ending_after(range.y);
		if (caret != -1) {
			// The range cannot move when that selection already ends on the last line.
			if (range.y + 1 == get_line_count() - 1) {
				continue;
			}
			_shift_selection_end_line(caret, 1);
		}

		// Each line of a range swaps places with the line below it, starting from the bottom.
		unfold_line(range.y + 1);
		for (int line = range.y; line >= range.x; line--) {
			unfold_line(line);
			swap_lines(line + 1, line);
		}
	}
	adjust_viewport_to_caret();
}

void CodeEdit::delete_lines() {
	EditScope scope(this);

	int line_offset = 0;
	for (const Point2i &range : get_line_ranges_from_carets()) {
		const int first = range.x + line_offset;
		const int last = range.y + line_offset;

		// The last line goes on its own first, to preserve carets.
		unfold_line(last);
		remove_line_at(last);
		if (first != last) {
			remove_text(first, 0, last, 0);
		}
		line_offset -= last - first + 1;
	}
	deselect();
}

void CodeEdit::_join_with_next_line(int in_line, const String &in_separator) {
	const String line_text = get_line(in_line);
	int keep = line_text.length();
	while (keep > 0 && is_whitespace(line_text[keep - 1])) {
		keep--;
	}

	const int next_indent = get_first_non_whitespace_column(in_line + 1);
	const bool next_is_blank = next_indent == get_line(in_line + 1).length();
	remove_text(in_line, keep, in_line + 1, next_indent);

	// A blank next line or an empty current line gets no separator.
	if (!next_is_blank && keep != 0) {
		insert_text(in_separator, in_line, keep);
	}
}

void CodeEdit::join_lines(const String &in_line_ending) {
	RETURN_IF_MSG(in_line_ending.contains_char('\n'), "Cannot join lines with a newline.");

	EditScope scope(this);

	// Every join removes one line, so later ranges move up by the joins made so far.
	int line_offset = 0;
	for (const Point2i &range : get_line_ranges_from_carets()) {
		for (int index = range.x; index <= range.y; index++) {
			const int line = index + line_offset;
			if (line + 1 >= get_line_count()) {
				break;
			}
			unfold_line(line);
			_join_with_next_line(line, in_line_ending);
			line_offset--;
		}
	}
}

void CodeEdit::duplicate_selection() {
	EditScope scope(this);

	// Carets without a selection copy their line. All lines they touch are unfolded first.
	for (int caret = 0; caret < get_caret_count(); caret++) {
		if (multicaret_edit_ignore_caret(caret)) {
			continue;
		}
		for (int line = get_selection_from_line(caret); line <= get_selection_to_line(caret); line++) {
			unfold_line(line);
		}
		if (!has_selection(caret)) {
			// The copy goes above the line, so the caret ends up on the second one.
			insert_text(get_line(get_caret_line(caret)) + "\n", get_caret_line(caret), 0);
		}
	}

	for (int caret = 0; caret < get_caret_count(); caret++) {
		if (!multicaret_edit_ignore_caret(caret) && has_selection(caret)) {
			// The copy goes before the selection, so the caret ends up on the second one.
			insert_text(get_selected_text(caret), get_selection_from_line(caret), get_selection_from_column(caret));
		}
	}
}

void CodeEdit::duplicate_lines() {
	EditScope scope(this);

	int line_offset = 0;
	for (const Point2i &range : get_line_ranges_from_carets(false, false)) {
		const int first = range.x + line_offset;
		const int last = range.y + line_offset;

		String copy;
		for (int line = first; line <= last; line++) {
			copy += get_line(line) + "\n";
			unfold_line(line);
		}
		insert_text(copy, first, 0);
		line_offset += last - first + 1;
	}
}

/* Visual */
Color CodeEdit::_get_brace_mismatch_color() const {
	return theme_cache.brace_mismatch_color;
}

Color CodeEdit::_get_code_folding_color() const {
	return theme_cache.code_folding_color;
}

Ref<Texture2D> CodeEdit::_get_folded_eol_icon() const {
	return theme_cache.folded_eol_icon;
}

void CodeEdit::register_members() {
	/* Indent management */
	ClassRegistry::bind_method(D_METHOD("set_indent_size", "size"), &CodeEdit::set_indent_size);
	ClassRegistry::bind_method(D_METHOD("get_indent_size"), &CodeEdit::get_indent_size);

	ClassRegistry::bind_method(D_METHOD("set_indent_using_spaces", "use_spaces"), &CodeEdit::set_indent_using_spaces);
	ClassRegistry::bind_method(D_METHOD("is_indent_using_spaces"), &CodeEdit::is_indent_using_spaces);

	ClassRegistry::bind_method(D_METHOD("set_auto_indent_enabled", "enable"), &CodeEdit::set_auto_indent_enabled);
	ClassRegistry::bind_method(D_METHOD("is_auto_indent_enabled"), &CodeEdit::is_auto_indent_enabled);

	ClassRegistry::bind_method(D_METHOD("set_auto_indent_prefixes", "prefixes"), &CodeEdit::set_auto_indent_prefixes);
	ClassRegistry::bind_method(D_METHOD("get_auto_indent_prefixes"), &CodeEdit::get_auto_indent_prefixes);

	ClassRegistry::bind_method(D_METHOD("do_indent"), &CodeEdit::do_indent);

	ClassRegistry::bind_method(D_METHOD("indent_lines"), &CodeEdit::indent_lines);
	ClassRegistry::bind_method(D_METHOD("unindent_lines"), &CodeEdit::unindent_lines);

	ClassRegistry::bind_method(D_METHOD("convert_indent", "from_line", "to_line"), &CodeEdit::convert_indent, DEFVAL(-1), DEFVAL(-1));

	/* Auto brace completion */
	ClassRegistry::bind_method(D_METHOD("set_auto_brace_completion_enabled", "enable"), &CodeEdit::set_auto_brace_completion_enabled);
	ClassRegistry::bind_method(D_METHOD("is_auto_brace_completion_enabled"), &CodeEdit::is_auto_brace_completion_enabled);

	ClassRegistry::bind_method(D_METHOD("set_highlight_matching_braces_enabled", "enable"), &CodeEdit::set_highlight_matching_braces_enabled);
	ClassRegistry::bind_method(D_METHOD("is_highlight_matching_braces_enabled"), &CodeEdit::is_highlight_matching_braces_enabled);

	ClassRegistry::bind_method(D_METHOD("add_auto_brace_completion_pair", "start_key", "end_key"), &CodeEdit::add_auto_brace_completion_pair);
	ClassRegistry::bind_method(D_METHOD("set_auto_brace_completion_pairs", "pairs"), &CodeEdit::set_auto_brace_completion_pairs);
	ClassRegistry::bind_method(D_METHOD("get_auto_brace_completion_pairs"), &CodeEdit::get_auto_brace_completion_pairs);

	ClassRegistry::bind_method(D_METHOD("has_auto_brace_completion_open_key", "open_key"), &CodeEdit::has_auto_brace_completion_open_key);
	ClassRegistry::bind_method(D_METHOD("has_auto_brace_completion_close_key", "close_key"), &CodeEdit::has_auto_brace_completion_close_key);

	ClassRegistry::bind_method(D_METHOD("get_auto_brace_completion_close_key", "open_key"), &CodeEdit::get_auto_brace_completion_close_key);

	/* Main Gutter */
	ClassRegistry::bind_method(D_METHOD("set_draw_breakpoints_gutter", "enable"), &CodeEdit::set_draw_breakpoints_gutter);
	ClassRegistry::bind_method(D_METHOD("is_drawing_breakpoints_gutter"), &CodeEdit::is_drawing_breakpoints_gutter);

	ClassRegistry::bind_method(D_METHOD("set_draw_bookmarks_gutter", "enable"), &CodeEdit::set_draw_bookmarks_gutter);
	ClassRegistry::bind_method(D_METHOD("is_drawing_bookmarks_gutter"), &CodeEdit::is_drawing_bookmarks_gutter);

	ClassRegistry::bind_method(D_METHOD("set_draw_executing_lines_gutter", "enable"), &CodeEdit::set_draw_executing_lines_gutter);
	ClassRegistry::bind_method(D_METHOD("is_drawing_executing_lines_gutter"), &CodeEdit::is_drawing_executing_lines_gutter);

	// Breakpoints
	ClassRegistry::bind_method(D_METHOD("set_line_as_breakpoint", "line", "breakpointed"), &CodeEdit::set_line_as_breakpoint);
	ClassRegistry::bind_method(D_METHOD("is_line_breakpointed", "line"), &CodeEdit::is_line_breakpointed);
	ClassRegistry::bind_method(D_METHOD("clear_breakpointed_lines"), &CodeEdit::clear_breakpointed_lines);
	ClassRegistry::bind_method(D_METHOD("get_breakpointed_lines"), &CodeEdit::get_breakpointed_lines);

	// Bookmarks
	ClassRegistry::bind_method(D_METHOD("set_line_as_bookmarked", "line", "bookmarked"), &CodeEdit::set_line_as_bookmarked);
	ClassRegistry::bind_method(D_METHOD("is_line_bookmarked", "line"), &CodeEdit::is_line_bookmarked);
	ClassRegistry::bind_method(D_METHOD("clear_bookmarked_lines"), &CodeEdit::clear_bookmarked_lines);
	ClassRegistry::bind_method(D_METHOD("get_bookmarked_lines"), &CodeEdit::get_bookmarked_lines);

	// Executing lines
	ClassRegistry::bind_method(D_METHOD("set_line_as_executing", "line", "executing"), &CodeEdit::set_line_as_executing);
	ClassRegistry::bind_method(D_METHOD("is_line_executing", "line"), &CodeEdit::is_line_executing);
	ClassRegistry::bind_method(D_METHOD("clear_executing_lines"), &CodeEdit::clear_executing_lines);
	ClassRegistry::bind_method(D_METHOD("get_executing_lines"), &CodeEdit::get_executing_lines);

	/* Line numbers */
	ClassRegistry::bind_method(D_METHOD("set_draw_line_numbers", "enable"), &CodeEdit::set_draw_line_numbers);
	ClassRegistry::bind_method(D_METHOD("is_draw_line_numbers_enabled"), &CodeEdit::is_draw_line_numbers_enabled);
	ClassRegistry::bind_method(D_METHOD("set_line_numbers_zero_padded", "enable"), &CodeEdit::set_line_numbers_zero_padded);
	ClassRegistry::bind_method(D_METHOD("is_line_numbers_zero_padded"), &CodeEdit::is_line_numbers_zero_padded);
	ClassRegistry::bind_method(D_METHOD("set_line_numbers_min_digits", "count"), &CodeEdit::set_line_numbers_min_digits);
	ClassRegistry::bind_method(D_METHOD("get_line_numbers_min_digits"), &CodeEdit::get_line_numbers_min_digits);

	/* Fold Gutter */
	ClassRegistry::bind_method(D_METHOD("set_draw_fold_gutter", "enable"), &CodeEdit::set_draw_fold_gutter);
	ClassRegistry::bind_method(D_METHOD("is_drawing_fold_gutter"), &CodeEdit::is_drawing_fold_gutter);

	/* Line folding */
	ClassRegistry::bind_method(D_METHOD("set_line_folding_enabled", "enabled"), &CodeEdit::set_line_folding_enabled);
	ClassRegistry::bind_method(D_METHOD("is_line_folding_enabled"), &CodeEdit::is_line_folding_enabled);

	ClassRegistry::bind_method(D_METHOD("can_fold_line", "line"), &CodeEdit::can_fold_line);

	ClassRegistry::bind_method(D_METHOD("fold_line", "line"), &CodeEdit::fold_line);
	ClassRegistry::bind_method(D_METHOD("unfold_line", "line"), &CodeEdit::unfold_line);
	ClassRegistry::bind_method(D_METHOD("fold_all_lines"), &CodeEdit::fold_all_lines);
	ClassRegistry::bind_method(D_METHOD("unfold_all_lines"), &CodeEdit::unfold_all_lines);
	ClassRegistry::bind_method(D_METHOD("toggle_foldable_line", "line"), &CodeEdit::toggle_foldable_line);
	ClassRegistry::bind_method(D_METHOD("toggle_foldable_lines_at_carets"), &CodeEdit::toggle_foldable_lines_at_carets);

	ClassRegistry::bind_method(D_METHOD("is_line_folded", "line"), &CodeEdit::is_line_folded);
	ClassRegistry::bind_method(D_METHOD("get_folded_lines"), &CodeEdit::get_folded_lines_bind);

	/* Code region */
	ClassRegistry::bind_method(D_METHOD("create_code_region"), &CodeEdit::create_code_region);
	ClassRegistry::bind_method(D_METHOD("get_code_region_start_tag"), &CodeEdit::get_code_region_start_tag);
	ClassRegistry::bind_method(D_METHOD("get_code_region_end_tag"), &CodeEdit::get_code_region_end_tag);
	ClassRegistry::bind_method(D_METHOD("set_code_region_tags", "start", "end"), &CodeEdit::set_code_region_tags, DEFVAL("region"), DEFVAL("endregion"));
	ClassRegistry::bind_method(D_METHOD("is_line_code_region_start", "line"), &CodeEdit::is_line_code_region_start);
	ClassRegistry::bind_method(D_METHOD("is_line_code_region_end", "line"), &CodeEdit::is_line_code_region_end);

	/* Delimiters */
	// Strings
	ClassRegistry::bind_method(D_METHOD("add_string_delimiter", "start_key", "end_key", "line_only"), &CodeEdit::add_string_delimiter, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("remove_string_delimiter", "start_key"), &CodeEdit::remove_string_delimiter);
	ClassRegistry::bind_method(D_METHOD("has_string_delimiter", "start_key"), &CodeEdit::has_string_delimiter);

	ClassRegistry::bind_method(D_METHOD("set_string_delimiters", "string_delimiters"), &CodeEdit::set_string_delimiters);
	ClassRegistry::bind_method(D_METHOD("clear_string_delimiters"), &CodeEdit::clear_string_delimiters);
	ClassRegistry::bind_method(D_METHOD("get_string_delimiters"), &CodeEdit::get_string_delimiters);

	ClassRegistry::bind_method(D_METHOD("is_in_string", "line", "column"), &CodeEdit::is_in_string, DEFVAL(-1));

	// Comments
	ClassRegistry::bind_method(D_METHOD("add_comment_delimiter", "start_key", "end_key", "line_only"), &CodeEdit::add_comment_delimiter, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("remove_comment_delimiter", "start_key"), &CodeEdit::remove_comment_delimiter);
	ClassRegistry::bind_method(D_METHOD("has_comment_delimiter", "start_key"), &CodeEdit::has_comment_delimiter);

	ClassRegistry::bind_method(D_METHOD("set_comment_delimiters", "comment_delimiters"), &CodeEdit::set_comment_delimiters);
	ClassRegistry::bind_method(D_METHOD("clear_comment_delimiters"), &CodeEdit::clear_comment_delimiters);
	ClassRegistry::bind_method(D_METHOD("get_comment_delimiters"), &CodeEdit::get_comment_delimiters);

	ClassRegistry::bind_method(D_METHOD("is_in_comment", "line", "column"), &CodeEdit::is_in_comment, DEFVAL(-1));

	// Util
	ClassRegistry::bind_method(D_METHOD("get_delimiter_start_key", "delimiter_index"), &CodeEdit::get_delimiter_start_key);
	ClassRegistry::bind_method(D_METHOD("get_delimiter_end_key", "delimiter_index"), &CodeEdit::get_delimiter_end_key);

	ClassRegistry::bind_method(D_METHOD("get_delimiter_start_position", "line", "column"), &CodeEdit::get_delimiter_start_position);
	ClassRegistry::bind_method(D_METHOD("get_delimiter_end_position", "line", "column"), &CodeEdit::get_delimiter_end_position);

	/* Code hint */
	ClassRegistry::bind_method(D_METHOD("set_code_hint", "code_hint"), &CodeEdit::set_code_hint);
	ClassRegistry::bind_method(D_METHOD("set_code_hint_draw_below", "draw_below"), &CodeEdit::set_code_hint_draw_below);

	/* Code Completion */
	BIND_ENUM_VALUE(KIND_CLASS);
	BIND_ENUM_VALUE(KIND_FUNCTION);
	BIND_ENUM_VALUE(KIND_SIGNAL);
	BIND_ENUM_VALUE(KIND_VARIABLE);
	BIND_ENUM_VALUE(KIND_MEMBER);
	BIND_ENUM_VALUE(KIND_ENUM);
	BIND_ENUM_VALUE(KIND_CONSTANT);
	BIND_ENUM_VALUE(KIND_ENTITY_PATH);
	BIND_ENUM_VALUE(KIND_FILE_PATH);
	BIND_ENUM_VALUE(KIND_PLAIN_TEXT);
	BIND_ENUM_VALUE(KIND_KEYWORD);

	BIND_ENUM_VALUE(LOCATION_LOCAL);
	BIND_ENUM_VALUE(LOCATION_PARENT_MASK);
	BIND_ENUM_VALUE(LOCATION_OTHER_USER_CODE)
	BIND_ENUM_VALUE(LOCATION_OTHER);

	ClassRegistry::bind_method(D_METHOD("get_text_for_code_completion"), &CodeEdit::get_text_for_code_completion);
	ClassRegistry::bind_method(D_METHOD("request_code_completion", "force"), &CodeEdit::request_code_completion, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("add_code_completion_option", "type", "display_text", "insert_text", "text_color", "icon", "value", "location"), &CodeEdit::add_code_completion_option, DEFVAL(Color(1, 1, 1)), DEFVAL(Ref<Resource>()), DEFVAL(Variant()), DEFVAL(LOCATION_OTHER));
	ClassRegistry::bind_method(D_METHOD("update_code_completion_options", "force"), &CodeEdit::update_code_completion_options);
	ClassRegistry::bind_method(D_METHOD("get_code_completion_options"), &CodeEdit::get_code_completion_options);
	ClassRegistry::bind_method(D_METHOD("get_code_completion_option", "index"), &CodeEdit::get_code_completion_option);
	ClassRegistry::bind_method(D_METHOD("get_code_completion_selected_index"), &CodeEdit::get_code_completion_selected_index);
	ClassRegistry::bind_method(D_METHOD("set_code_completion_selected_index", "index"), &CodeEdit::set_code_completion_selected_index);

	ClassRegistry::bind_method(D_METHOD("confirm_code_completion", "replace"), &CodeEdit::confirm_code_completion, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("cancel_code_completion"), &CodeEdit::cancel_code_completion);

	ClassRegistry::bind_method(D_METHOD("set_code_completion_enabled", "enable"), &CodeEdit::set_code_completion_enabled);
	ClassRegistry::bind_method(D_METHOD("is_code_completion_enabled"), &CodeEdit::is_code_completion_enabled);

	ClassRegistry::bind_method(D_METHOD("set_code_completion_prefixes", "prefixes"), &CodeEdit::set_code_completion_prefixes);
	ClassRegistry::bind_method(D_METHOD("get_code_completion_prefixes"), &CodeEdit::get_code_completion_prefixes);

	// Overridable

	ORBLIT_VIRTUAL_BIND(_confirm_code_completion, "replace")
	ORBLIT_VIRTUAL_BIND(_request_code_completion, "force")
	ORBLIT_VIRTUAL_BIND(_filter_code_completion_candidates, "candidates")

	/* Line length guidelines */
	ClassRegistry::bind_method(D_METHOD("set_line_length_guidelines", "guideline_columns"), &CodeEdit::set_line_length_guidelines);
	ClassRegistry::bind_method(D_METHOD("get_line_length_guidelines"), &CodeEdit::get_line_length_guidelines);

	/* Symbol lookup */
	ClassRegistry::bind_method(D_METHOD("set_symbol_lookup_on_click_enabled", "enable"), &CodeEdit::set_symbol_lookup_on_click_enabled);
	ClassRegistry::bind_method(D_METHOD("is_symbol_lookup_on_click_enabled"), &CodeEdit::is_symbol_lookup_on_click_enabled);

	ClassRegistry::bind_method(D_METHOD("get_text_for_symbol_lookup"), &CodeEdit::get_text_for_symbol_lookup);
	ClassRegistry::bind_method(D_METHOD("get_text_with_cursor_char", "line", "column"), &CodeEdit::get_text_with_cursor_char);

	ClassRegistry::bind_method(D_METHOD("set_symbol_lookup_word_as_valid", "valid"), &CodeEdit::set_symbol_lookup_word_as_valid);

	/* Symbol tooltip */
	ClassRegistry::bind_method(D_METHOD("set_symbol_tooltip_on_hover_enabled", "enable"), &CodeEdit::set_symbol_tooltip_on_hover_enabled);
	ClassRegistry::bind_method(D_METHOD("is_symbol_tooltip_on_hover_enabled"), &CodeEdit::is_symbol_tooltip_on_hover_enabled);

	/* Text manipulation */
	ClassRegistry::bind_method(D_METHOD("move_lines_up"), &CodeEdit::move_lines_up);
	ClassRegistry::bind_method(D_METHOD("move_lines_down"), &CodeEdit::move_lines_down);
	ClassRegistry::bind_method(D_METHOD("delete_lines"), &CodeEdit::delete_lines);
	ClassRegistry::bind_method(D_METHOD("join_lines", "line_ending"), &CodeEdit::join_lines, DEFVAL(" "));
	ClassRegistry::bind_method(D_METHOD("duplicate_selection"), &CodeEdit::duplicate_selection);
	ClassRegistry::bind_method(D_METHOD("duplicate_lines"), &CodeEdit::duplicate_lines);

	/* Inspector */
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "symbol_lookup_on_click"), "set_symbol_lookup_on_click_enabled", "is_symbol_lookup_on_click_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "symbol_tooltip_on_hover"), "set_symbol_tooltip_on_hover_enabled", "is_symbol_tooltip_on_hover_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "line_folding"), "set_line_folding_enabled", "is_line_folding_enabled");

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_INT32_ARRAY, "line_length_guidelines"), "set_line_length_guidelines", "get_line_length_guidelines");

	ADD_GROUP("Gutters", "gutters_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "gutters_draw_breakpoints_gutter"), "set_draw_breakpoints_gutter", "is_drawing_breakpoints_gutter");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "gutters_draw_bookmarks"), "set_draw_bookmarks_gutter", "is_drawing_bookmarks_gutter");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "gutters_draw_executing_lines"), "set_draw_executing_lines_gutter", "is_drawing_executing_lines_gutter");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "gutters_draw_line_numbers"), "set_draw_line_numbers", "is_draw_line_numbers_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "gutters_zero_pad_line_numbers"), "set_line_numbers_zero_padded", "is_line_numbers_zero_padded");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "gutters_line_numbers_min_digits", PROPERTY_HINT_RANGE, "1,5,1"), "set_line_numbers_min_digits", "get_line_numbers_min_digits");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "gutters_draw_fold_gutter"), "set_draw_fold_gutter", "is_drawing_fold_gutter");

	ADD_GROUP("Delimiters", "delimiter_");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "delimiter_strings"), "set_string_delimiters", "get_string_delimiters");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "delimiter_comments"), "set_comment_delimiters", "get_comment_delimiters");

	ADD_GROUP("Code Completion", "code_completion_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "code_completion_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_code_completion_enabled", "is_code_completion_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "code_completion_prefixes"), "set_code_completion_prefixes", "get_code_completion_prefixes");

	ADD_GROUP("Indentation", "indent_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "indent_size"), "set_indent_size", "get_indent_size");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "indent_use_spaces"), "set_indent_using_spaces", "is_indent_using_spaces");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "indent_automatic"), "set_auto_indent_enabled", "is_auto_indent_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "indent_automatic_prefixes"), "set_auto_indent_prefixes", "get_auto_indent_prefixes");

	ADD_GROUP("Auto Brace Completion", "auto_brace_completion_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_brace_completion_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_auto_brace_completion_enabled", "is_auto_brace_completion_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_brace_completion_highlight_matching"), "set_highlight_matching_braces_enabled", "is_highlight_matching_braces_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "auto_brace_completion_pairs", PROPERTY_HINT_TYPE_STRING, "String;String"), "set_auto_brace_completion_pairs", "get_auto_brace_completion_pairs");

	/* Signals */
	/* Gutters */
	ADD_SIGNAL(MethodInfo("breakpoint_toggled", PropertyInfo(Variant::INT, "line")));

	/* Code Completion */
	ADD_SIGNAL(MethodInfo("code_completion_requested"));

	/* Symbol lookup */
	ADD_SIGNAL(MethodInfo("symbol_lookup", PropertyInfo(Variant::STRING, "symbol"), PropertyInfo(Variant::INT, "line"), PropertyInfo(Variant::INT, "column")));
	ADD_SIGNAL(MethodInfo("symbol_validate", PropertyInfo(Variant::STRING, "symbol")));

	/* Symbol tooltip */
	ADD_SIGNAL(MethodInfo("symbol_hovered", PropertyInfo(Variant::STRING, "symbol"), PropertyInfo(Variant::INT, "line"), PropertyInfo(Variant::INT, "column")));

	/* Theme items */
	/* Gutters */
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, CodeEdit, code_folding_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, CodeEdit, folded_code_region_color);
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, CodeEdit, can_fold_icon, "can_fold");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, CodeEdit, folded_icon, "folded");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, CodeEdit, can_fold_code_region_icon, "can_fold_code_region");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, CodeEdit, folded_code_region_icon, "folded_code_region");
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, CodeEdit, folded_eol_icon);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, CodeEdit, completion_color_bg);

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, CodeEdit, breakpoint_color);
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, CodeEdit, breakpoint_icon, "breakpoint");

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, CodeEdit, bookmark_color);
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, CodeEdit, bookmark_icon, "bookmark");

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, CodeEdit, executing_line_color);
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, CodeEdit, executing_line_icon, "executing_line");

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, CodeEdit, line_number_color);

	/* Code Completion */
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, CodeEdit, code_completion_style, "completion");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_CONSTANT, CodeEdit, code_completion_icon_separation, "h_separation", "ItemList");

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_CONSTANT, CodeEdit, code_completion_max_width, "completion_max_width");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_CONSTANT, CodeEdit, code_completion_max_lines, "completion_lines");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_CONSTANT, CodeEdit, code_completion_scroll_width, "completion_scroll_width");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_COLOR, CodeEdit, code_completion_scroll_color, "completion_scroll_color");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_COLOR, CodeEdit, code_completion_scroll_hovered_color, "completion_scroll_hovered_color");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_COLOR, CodeEdit, code_completion_background_color, "completion_background_color");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_COLOR, CodeEdit, code_completion_selected_color, "completion_selected_color");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_COLOR, CodeEdit, code_completion_existing_color, "completion_existing_color");

	/* Code hint */
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_STYLEBOX, CodeEdit, code_hint_style, "panel", "TooltipPanel");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, CodeEdit, code_hint_color, "font_color", "TooltipLabel");

	/* Line length guideline */
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, CodeEdit, line_length_guideline_color);

	/* Other visuals */
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, CodeEdit, style_normal, "normal");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, CodeEdit, style_readonly, "read_only");

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, CodeEdit, brace_mismatch_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT, CodeEdit, font);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT_SIZE, CodeEdit, font_size);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, CodeEdit, line_spacing);
}

/* Auto brace completion */
int CodeEdit::_get_auto_brace_pair_open_at_pos(int in_line, int in_col) const {
	const String &line = get_line(in_line);
	int caret_col = MIN(in_col, line.length());

	/* Should be fast enough, expecting low amount of pairs... */
	for (int i = 0; i < auto_brace_completion_pairs.size(); i++) {
		const String &open_key = auto_brace_completion_pairs[i].open_key;
		if (caret_col < open_key.length()) {
			continue;
		}

		bool is_match = true;
		for (int j = 0; j < open_key.length(); j++) {
			if (line[(caret_col - 1) - j] != open_key[(open_key.length() - 1) - j]) {
				is_match = false;
				break;
			}
		}

		if (is_match) {
			return i;
		}
	}
	return -1;
}

int CodeEdit::_get_auto_brace_pair_close_at_pos(int in_line, int in_col) const {
	const String &line = get_line(in_line);

	/* Should be fast enough, expecting low amount of pairs... */
	for (int i = 0; i < auto_brace_completion_pairs.size(); i++) {
		if (in_col + auto_brace_completion_pairs[i].close_key.length() > line.length()) {
			continue;
		}

		bool is_match = true;
		for (int j = 0; j < auto_brace_completion_pairs[i].close_key.length(); j++) {
			if (line[in_col + j] != auto_brace_completion_pairs[i].close_key[j]) {
				is_match = false;
				break;
			}
		}

		if (is_match) {
			return i;
		}
	}
	return -1;
}

/* Gutters */
void CodeEdit::_gutter_clicked(int in_line, int in_gutter) {
	bool shift_pressed = Input::get_singleton()->is_key_pressed(Key::SHIFT);

	if (in_gutter == main_gutter) {
		if (draw_breakpoints && !shift_pressed) {
			set_line_as_breakpoint(in_line, !is_line_breakpointed(in_line));
		} else if (draw_bookmarks && shift_pressed) {
			set_line_as_bookmarked(in_line, !is_line_bookmarked(in_line));
		}
		return;
	}

	if (in_gutter == line_number_gutter) {
		remove_secondary_carets();
		set_selection_mode(TextEdit::SelectionMode::SELECTION_MODE_LINE);
		if (in_line == get_line_count() - 1) {
			select(in_line, 0, in_line, INT_MAX);
		} else {
			select(in_line, 0, in_line + 1, 0);
		}
		return;
	}

	if (in_gutter == fold_gutter) {
		if (is_line_folded(in_line)) {
			unfold_line(in_line);
		} else if (can_fold_line(in_line)) {
			fold_line(in_line);
		}
		return;
	}
}

void CodeEdit::_update_gutter_indexes() {
	for (int i = 0; i < get_gutter_count(); i++) {
		const String name = get_gutter_name(i);
		if (name == "main_gutter") {
			main_gutter = i;
		} else if (name == "line_numbers") {
			line_number_gutter = i;
		} else if (name == "fold_gutter") {
			fold_gutter = i;
		}
	}
}

/* Code Region */
void CodeEdit::_update_code_region_tags() {
	code_region_start_string = "";
	code_region_end_string = "";

	if (code_region_start_tag.is_empty() || code_region_end_tag.is_empty()) {
		return;
	}

	// A shorter delimiter has higher priority.
	for (int i = delimiters.size() - 1; i >= 0; i--) {
		if (delimiters[i].type != DelimiterType::TYPE_COMMENT) {
			continue;
		}
		if (delimiters[i].end_key.is_empty() && delimiters[i].line_only == true) {
			code_region_start_string = delimiters[i].start_key + code_region_start_tag;
			code_region_end_string = delimiters[i].start_key + code_region_end_tag;
			return;
		}
	}
}

/* Delimiters */
namespace {

// Where a scan for the end of a region stopped, and whether the end key was seen.
struct RegionEndScan {
	int stop = 0;
	bool found = false;

	// The region still open after the scan: none if the end key was seen.
	int region_after(int in_region) const { return found ? -1 : in_region; }
};

// A backslash hides the character after it, so a run of backslash pairs is stepped over.
int skip_escape_pairs(const String &in_text, int in_pos) {
	const int length = in_text.length();
	while (in_pos < length && in_text[in_pos] == '\\') {
		in_pos += 2;
	}
	return in_pos;
}

bool text_has_key_at(const String &in_text, int in_pos, const String &in_key) {
	const int key_length = in_key.length();
	if (in_text.length() - in_pos < key_length) {
		return false;
	}
	const char32_t *text_chars = in_text.get_data();
	const char32_t *key_chars = in_key.get_data();
	for (int k = 0; k < key_length; k++) {
		if (text_chars[in_pos + k] != key_chars[k]) {
			return false;
		}
	}
	return true;
}

// Only symbol characters can begin an end key, and a backslash hides the symbol after it.
RegionEndScan scan_for_region_end(const String &in_text, int in_pos, const String &in_end_key) {
	const int length = in_text.length();
	const int key_length = in_end_key.length();
	for (; in_pos < length; in_pos++) {
		if (length - in_pos < key_length) {
			break;
		}
		const char32_t chr = in_text[in_pos];
		if (!is_symbol(chr)) {
			continue;
		}
		if (chr == '\\') {
			in_pos++;
			continue;
		}
		if (text_has_key_at(in_text, in_pos, in_end_key)) {
			return { in_pos, true };
		}
	}
	return { in_pos, false };
}

} // namespace

int CodeEdit::_get_line_end_region(int in_line) const {
	if (in_line < 0 || delimiter_cache[in_line].is_empty()) {
		return -1;
	}
	return delimiter_cache[in_line].back()->value();
}

int CodeEdit::_find_delimiter_starting_at(const String &in_text, int in_pos) const {
	for (int d = 0; d < delimiters.size(); d++) {
		if (text_has_key_at(in_text, in_pos, delimiters[d].start_key)) {
			return d;
		}
	}
	return -1;
}

bool CodeEdit::_region_runs_to_line_end(int in_region, int in_pos_after_start, int in_line_length) const {
	const Delimiter &region = delimiters[in_region];
	return region.end_key.is_empty() || region.line_only || in_pos_after_start + region.end_key.length() > in_line_length;
}

void CodeEdit::_resize_delimiter_cache(int in_from_line, int in_to_line) {
	const int first_line = MIN(in_from_line, in_to_line);
	const int last_line = MAX(in_from_line, in_to_line);
	if (in_to_line < in_from_line) {
		for (int line = last_line; line > first_line; line--) {
			delimiter_cache.remove_at(line);
		}
	} else {
		for (int line = first_line; line < last_line; line++) {
			delimiter_cache.insert(line, RBMap<int, int>());
		}
	}
}

void CodeEdit::_scan_line_delimiters(int in_line) {
	RBMap<int, int> &marks = delimiter_cache.write[in_line];
	marks.clear();

	int open_region = _get_line_end_region(in_line - 1);
	const String line_text = get_line(in_line);
	const int length = line_text.length();
	if (length == 0) {
		// An empty line has no column to mark, so column 0 carries the open region through it.
		if (open_region != -1) {
			marks[0] = open_region;
		}
		return;
	}

	for (int pos = 0; pos < length; pos++) {
		int scan = skip_escape_pairs(line_text, pos);
		bool opened_here = false;
		if (open_region == -1) {
			open_region = _find_delimiter_starting_at(line_text, scan);
			if (open_region == -1) {
				continue;
			}
			opened_here = true;
			marks[scan + 1] = open_region;
			scan += delimiters[open_region].start_key.length();
			if (_region_runs_to_line_end(open_region, scan, length)) {
				break;
			}
		}

		const String &end_key = delimiters[open_region].end_key;
		const RegionEndScan end_scan = scan_for_region_end(line_text, scan, end_key);
		pos = end_scan.stop + end_key.length() - 1;
		// A region that opened here and never closed is already marked by its start.
		if (!opened_here || end_scan.found) {
			marks[pos + 1] = end_scan.region_after(open_region);
		}
		open_region = -1;
	}

	// Leaving the loop with a region open means it runs to the end of the line, and a line-only region closes there.
	if (open_region != -1 && delimiters[open_region].line_only) {
		marks[length + 1] = -1;
	}
}

void CodeEdit::_update_delimiter_cache(int in_from_line, int in_to_line) {
	if (delimiters.is_empty()) {
		return;
	}

	const int line_count = get_line_count();
	if (in_to_line == -1) {
		in_to_line = line_count;
	}
	_resize_delimiter_cache(in_from_line, in_to_line);

	// A line that ends in a different region than before changes how the next line starts, so the rescan extends by one line.
	int last_line = MAX(in_from_line, in_to_line);
	for (int line = MIN(in_from_line, in_to_line); line < MIN(last_line + 1, line_count); line++) {
		const int end_region_before = _get_line_end_region(line);
		_scan_line_delimiters(line);
		if (line == last_line && end_region_before != _get_line_end_region(line)) {
			last_line = MIN(last_line + 1, line_count);
		}
	}
}

int CodeEdit::_is_in_delimiter(int in_line, int in_column, DelimiterType in_type_arg) const {
	if (delimiters.is_empty() || in_line >= delimiter_cache.size()) {
		return -1;
	}
	RETURN_VALUE_IF_BAD_INDEX(in_line, get_line_count(), 0);

	int region = _get_line_end_region(in_line - 1);
	bool in_region = region != -1 && delimiters[region].type == in_type_arg;
	for (RBMap<int, int>::Element *E = delimiter_cache[in_line].front(); E; E = E->next()) {
		/* If column is specified, loop until the key is larger then the column. */
		if (in_column != -1) {
			if (E->key() > in_column) {
				break;
			}
			in_region = E->value() != -1 && delimiters[E->value()].type == in_type_arg;
			region = in_region ? E->value() : -1;
			continue;
		}

		/* If no column, calculate if the entire line is a region       */
		/* excluding whitespace.                                       */
		const String line = get_line(in_line);
		if (!in_region) {
			if (E->value() == -1 || delimiters[E->value()].type != in_type_arg) {
				break;
			}

			region = E->value();
			in_region = true;
			for (int i = E->key() - 2; i >= 0; i--) {
				if (!is_whitespace(line[i])) {
					return -1;
				}
			}
		}

		if (delimiters[region].line_only) {
			return region;
		}

		int end_col = E->key();
		if (E->value() != -1) {
			if (!E->next()) {
				return region;
			}
			end_col = E->next()->key();
		}

		for (int i = end_col; i < line.length(); i++) {
			if (!is_whitespace(line[i])) {
				return -1;
			}
		}
		return region;
	}
	return in_region ? region : -1;
}

void CodeEdit::_add_delimiter(const String &in_start_key, const String &in_end_key, bool in_line_only, DelimiterType in_type_arg) {
	// If we are the editor allow "null" as a valid start key, otherwise users cannot add delimiters via the inspector.
	if (!(Engine::get_singleton()->is_editor_hint() && in_start_key == "null")) {
		RETURN_IF_MSG(in_start_key.is_empty(), "delimiter start key cannot be empty");

		for (int i = 0; i < in_start_key.length(); i++) {
			RETURN_IF_MSG(!is_symbol(in_start_key[i]), "delimiter must start with a symbol");
		}
	}

	if (in_end_key.length() > 0) {
		for (int i = 0; i < in_end_key.length(); i++) {
			RETURN_IF_MSG(!is_symbol(in_end_key[i]), "delimiter must end with a symbol");
		}
	}

	int at = 0;
	for (int i = 0; i < delimiters.size(); i++) {
		RETURN_IF_MSG(delimiters[i].start_key == in_start_key, "delimiter with start key '" + in_start_key + "' already exists.");
		if (in_start_key.length() < delimiters[i].start_key.length()) {
			at++;
		} else {
			break;
		}
	}

	Delimiter delimiter;
	delimiter.type = in_type_arg;
	delimiter.start_key = in_start_key;
	delimiter.end_key = in_end_key;
	delimiter.line_only = in_line_only || in_end_key.is_empty();
	delimiters.insert(at, delimiter);
	if (!setting_delimiters) {
		delimiter_cache.clear();
		_update_delimiter_cache();
	}
	if (in_type_arg == DelimiterType::TYPE_COMMENT) {
		_update_code_region_tags();
	}
}

void CodeEdit::_remove_delimiter(const String &in_start_key, DelimiterType in_type_arg) {
	for (int i = 0; i < delimiters.size(); i++) {
		if (delimiters[i].start_key != in_start_key) {
			continue;
		}

		if (delimiters[i].type != in_type_arg) {
			break;
		}

		delimiters.remove_at(i);
		if (!setting_delimiters) {
			delimiter_cache.clear();
			_update_delimiter_cache();
		}
		if (in_type_arg == DelimiterType::TYPE_COMMENT) {
			_update_code_region_tags();
		}
		break;
	}
}

bool CodeEdit::_has_delimiter(const String &in_start_key, DelimiterType in_type_arg) const {
	for (int i = 0; i < delimiters.size(); i++) {
		if (delimiters[i].start_key == in_start_key) {
			return delimiters[i].type == in_type_arg;
		}
	}
	return false;
}

void CodeEdit::_set_delimiters(const TypedArray<String> &in_delimiters, DelimiterType in_type_arg) {
	setting_delimiters = true;
	_clear_delimiters(in_type_arg);

	for (int i = 0; i < in_delimiters.size(); i++) {
		String key = in_delimiters[i];

		if (key.is_empty()) {
			continue;
		}

		const String start_key = key.get_slicec(' ', 0);
		const String end_key = key.get_slice_count(" ") > 1 ? key.get_slicec(' ', 1) : String();

		_add_delimiter(start_key, end_key, end_key.is_empty(), in_type_arg);
	}
	setting_delimiters = false;
	_update_delimiter_cache();
}

void CodeEdit::_clear_delimiters(DelimiterType in_type_arg) {
	for (int i = delimiters.size() - 1; i >= 0; i--) {
		if (delimiters[i].type == in_type_arg) {
			delimiters.remove_at(i);
		}
	}
	delimiter_cache.clear();
	if (!setting_delimiters) {
		_update_delimiter_cache();
	}
	if (in_type_arg == DelimiterType::TYPE_COMMENT) {
		_update_code_region_tags();
	}
}

TypedArray<String> CodeEdit::_get_delimiters(DelimiterType in_type_arg) const {
	TypedArray<String> out_delimiters;
	for (int i = 0; i < delimiters.size(); i++) {
		if (delimiters[i].type != in_type_arg) {
			continue;
		}
		out_delimiters.push_back(delimiters[i].start_key + (delimiters[i].end_key.is_empty() ? "" : " " + delimiters[i].end_key));
	}
	return out_delimiters;
}

void CodeEdit::_update_scroll_selected_line(float in_mouse_y) {
	float percent = (float)(in_mouse_y - code_completion_scroll_rect.position.y) / code_completion_scroll_rect.size.height;
	percent = CLAMP(percent, 0.0f, 1.0f);

	code_completion_current_selected = (int)(percent * (code_completion_options.size() - 1));
	code_completion_force_item_center = -1;
	code_completion_pan_offset = 0.0f;
}

// The two lines are where the end of an edit sat before and after it. Their
// difference is how far the lines below moved.
void CodeEdit::_lines_edited_from(int in_line_before, int in_line_after) {
	_update_delimiter_cache(in_line_before, in_line_after);

	if (in_line_before == in_line_after) {
		return;
	}

	edited_line_shift += in_line_after - in_line_before;
	const int upper_line = MIN(in_line_before, in_line_after);
	first_edited_line = (first_edited_line == -1) ? upper_line : MIN(first_edited_line, upper_line);
}

void CodeEdit::_text_set() {
	first_edited_line = 0;
	_text_changed();
}

void CodeEdit::_text_changed() {
	if (code_completion_active && get_line(get_caret_line()) != code_completion_line) {
		cancel_code_completion();
	}

	if (first_edited_line == -1) {
		return;
	}

	_update_line_number_digits();
	_follow_moved_breakpoints();

	first_edited_line = -1;
	edited_line_shift = 0;
}

// A breakpoint whose line lost its mark was removed or overwritten by the edit.
// If the text moved, the mark may sit on another line now, so the breakpoint
// follows it there. Each change is announced once.
void CodeEdit::_follow_moved_breakpoints() {
	const int line_count = get_line_count();

	Vector<int> tracked_lines;
	for (const KeyValue<int, bool> &entry : breakpointed_lines) {
		tracked_lines.push_back(entry.key);
	}

	for (const int line : tracked_lines) {
		const bool still_marked = line < line_count && is_line_breakpointed(line);
		if (line < first_edited_line || still_marked) {
			continue;
		}

		breakpointed_lines.erase(line);
		emit_signal(CACHED_NAME("breakpoint_toggled"), line);

		const int moved_to = line + edited_line_shift;
		if (moved_to > -1 && moved_to < line_count && is_line_breakpointed(moved_to)) {
			emit_signal(CACHED_NAME("breakpoint_toggled"), moved_to);
			breakpointed_lines[moved_to] = true;
		}
	}
}

void CodeEdit::_line_col_changed() {
	if (!code_completion_active) {
		return;
	}

	if (get_caret_line() != code_completion_caret_line || get_caret_column() != code_completion_caret_column) {
		cancel_code_completion();
	}
}

namespace {

struct DefaultBracePair {
	const char *open_key;
	const char *close_key;
};

// A bracket or a quote closes itself when it is typed.
const DefaultBracePair DEFAULT_BRACE_PAIRS[] = {
	{ "(", ")" },
	{ "{", "}" },
	{ "[", "]" },
	{ "\"", "\"" },
	{ "'", "'" },
};

// A line that ends with one of these opens an indented block.
const char32_t DEFAULT_INDENT_PREFIXES[] = { U':', U'{', U'[', U'(' };

const char *const DEFAULT_STRING_QUOTES[] = { "\"", "'" };

} // namespace

CodeEdit::CodeEdit() {
	_install_default_syntax();

	set_layout_direction(LAYOUT_DIRECTION_LTR);
	set_text_direction(TEXT_DIRECTION_LTR);

	_add_hidden_custom_gutter("main_gutter", member_callable(this, &CodeEdit::_main_gutter_draw_callback));
	_add_hidden_custom_gutter("line_numbers", member_callable(this, &CodeEdit::_line_number_draw_callback));
	_add_hidden_custom_gutter("fold_gutter", member_callable(this, &CodeEdit::_fold_gutter_draw_callback));

	_add_symbol_tooltip_timer();
	add_user_signal(MethodInfo("_fold_line_updated"));
	_listen_to_own_signals();

	_update_gutter_indexes();
	// Only the main gutter passes its marks on when two lines are merged.
	set_gutter_overwritable(main_gutter, true);
}

void CodeEdit::_install_default_syntax() {
	for (const char32_t prefix : DEFAULT_INDENT_PREFIXES) {
		auto_indent_prefixes.insert(prefix);
	}
	for (const DefaultBracePair &pair : DEFAULT_BRACE_PAIRS) {
		add_auto_brace_completion_pair(pair.open_key, pair.close_key);
	}
	for (const char *quote : DEFAULT_STRING_QUOTES) {
		add_string_delimiter(quote, quote, false);
	}
}

void CodeEdit::_add_hidden_custom_gutter(const String &in_name, const Callable &in_draw) {
	const int gutter = get_gutter_count();
	add_gutter();
	set_gutter_name(gutter, in_name);
	set_gutter_draw(gutter, false);
	set_gutter_type(gutter, GUTTER_TYPE_CUSTOM);
	set_gutter_custom_draw(gutter, in_draw);
}

void CodeEdit::_add_symbol_tooltip_timer() {
	symbol_tooltip_timer = heap_new(Timer);
	// _apply_project_settings() replaces the wait time with the project setting.
	symbol_tooltip_timer->set_wait_time(0.5);
	symbol_tooltip_timer->set_one_shot(true);
	symbol_tooltip_timer->connect("timeout", member_callable(this, &CodeEdit::_on_symbol_tooltip_timer_timeout));
	add_child(symbol_tooltip_timer, false, INTERNAL_MODE_FRONT);
}

void CodeEdit::_listen_to_own_signals() {
	connect("lines_edited_from", member_callable(this, &CodeEdit::_lines_edited_from));
	connect("text_set", member_callable(this, &CodeEdit::_text_set));
	connect(SCENE_NAME(text_changed), member_callable(this, &CodeEdit::_text_changed));
	connect("caret_changed", member_callable(this, &CodeEdit::_line_col_changed));

	connect("gutter_clicked", member_callable(this, &CodeEdit::_gutter_clicked));
	connect("gutter_added", member_callable(this, &CodeEdit::_update_gutter_indexes));
	connect("gutter_removed", member_callable(this, &CodeEdit::_update_gutter_indexes));
}

CodeEdit::~CodeEdit() {
	_clear_line_number_text_cache();
}

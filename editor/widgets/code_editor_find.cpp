/**************************************************************************/
/*  code_editor_find.cpp                                                  */

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_string_names.h"
#include "editor/widgets/code_editor.h"
#include "scene/ui/button.h"
#include "scene/ui/check_box.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"

using CodeEditorRules::FindStep;
using CodeEditorRules::ReplaceBounds;

// Implemented in input(..) as the LineEdit consumes the Escape pressed key.
void FindReplaceBar::input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	const Ref<InputEventKey> key = in_event;
	if (key.is_null() || !key->is_action_pressed(CACHED_NAME("ui_cancel"), false, true)) {
		return;
	}
	Control *focus_owner = get_viewport()->gui_get_focus_owner();
	const bool focus_is_inside = focus_owner && is_ancestor_of(focus_owner);
	if (focus_is_inside || text_editor->has_focus()) {
		_hide_bar();
		accept_event();
	}
}

void FindReplaceBar::_update_flags(bool in_direction_backwards) {
	flags = CodeEditorRules::get_search_flags(is_whole_words(), is_case_sensitive(), in_direction_backwards);
}

void FindReplaceBar::_reset_results() {
	needs_to_count_results = true;
	results_count = -1;
	results_count_to_current = -1;
}

void FindReplaceBar::_restart_search() {
	_reset_results();
	search_current();
}

void FindReplaceBar::_reveal_match(Point2i in_position, int in_length) {
	text_editor->unfold_line(in_position.y);
	text_editor->select(in_position.y, in_position.x, in_position.y, in_position.x + in_length);
	base_text_editor->center_viewport_to_caret();
	text_editor->set_code_hint("");
	// The caret move that follows must not ask for a new count.
	line_col_changed_for_result = true;
}

bool FindReplaceBar::_search(uint32_t in_flags_arg, int in_from_line, int in_from_col) {
	if (!preserve_cursor) {
		text_editor->remove_secondary_carets();
	}
	const String text = get_search_text();
	const Point2i pos = text_editor->search(text, in_flags_arg, in_from_line, in_from_col);
	const bool found = pos.x != -1;

	if (found && !preserve_cursor && !is_selection_only()) {
		_reveal_match(pos, text.length());
	}
	text_editor->set_search_text(found ? text : String());
	text_editor->set_search_flags(in_flags_arg);

	if (found) {
		result_col = pos.x;
		result_line = pos.y;
		_update_results_count();
	} else {
		result_line = result_col = -1;
		results_count = 0;
	}
	_update_matches_display();
	return found;
}

bool FindReplaceBar::_get_selection_bounds(ReplaceBounds &out_bounds) const {
	if (!text_editor->has_selection(0)) {
		return false;
	}
	out_bounds.begin = Point2i(text_editor->get_selection_from_line(0), text_editor->get_selection_from_column(0));
	out_bounds.end = Point2i(text_editor->get_selection_to_line(0), text_editor->get_selection_to_column(0));
	return true;
}

void FindReplaceBar::_restrict_caret_to(Point2i in_position) {
	text_editor->set_caret_line(in_position.x, false, true, -1, 0);
	text_editor->set_caret_column(in_position.y, true, 0);
}

void FindReplaceBar::_replace() {
	text_editor->begin_complex_operation();
	text_editor->remove_secondary_carets();

	ReplaceBounds bounds = ReplaceBounds::unbounded();
	const bool inside_selection = _get_selection_bounds(bounds) && is_selection_only();
	if (!inside_selection) {
		bounds = ReplaceBounds::unbounded();
	}
	const String replacement = get_replace_text();
	const int search_length = get_search_text().length();

	if (inside_selection) {
		// The search below looks from the start of the selection.
		_restrict_caret_to(bounds.begin);
	}

	if (search_current()) {
		const Point2i match_from(result_line, result_col);
		const Point2i match_to(result_line, result_col + search_length);
		text_editor->unfold_line(result_line);
		text_editor->select(result_line, result_col, result_line, match_to.y, 0);
		if (bounds.contains(match_from, match_to)) {
			text_editor->insert_text_at_caret(replacement, 0);
			bounds.follow_replacement(match_to, replacement.length() - search_length);
		}
	}
	text_editor->end_complex_operation();
	_reset_results();

	if (inside_selection) {
		// Select the range again, so the next replace stays inside it.
		text_editor->select(bounds.begin.x, bounds.begin.y, bounds.end.x, bounds.end.y, 0);
	} else {
		text_editor->deselect(0);
	}
}

int FindReplaceBar::_replace_matches(const String &in_replacement, ReplaceBounds &io_bounds) {
	const int search_length = get_search_text().length();
	int replaced = 0;
	Point2i previous(-1, -1);

	if (!search_current()) {
		return replaced;
	}
	do {
		const Point2i match_from(result_line, result_col);
		const Point2i match_to(result_line, result_col + search_length);
		if (match_from < previous) {
			break; // The search came round to the start again.
		}
		previous = Point2i(result_line, result_col + in_replacement.length());

		text_editor->unfold_line(result_line);
		text_editor->select(result_line, result_col, result_line, match_to.y, 0);
		if (!io_bounds.contains(match_from, match_to)) {
			break;
		}
		text_editor->insert_text_at_caret(in_replacement, 0);
		io_bounds.follow_replacement(match_to, in_replacement.length() - search_length);
		replaced++;
	} while (search_next());
	return replaced;
}

void FindReplaceBar::_replace_all() {
	text_editor->begin_complex_operation();
	text_editor->remove_secondary_carets();
	// Every edit would start a new search, one search at the end is enough.
	text_editor->disconnect(SCENE_NAME(text_changed), member_callable(this, &FindReplaceBar::_editor_text_changed));
	const Point2i origin(text_editor->get_caret_line(0), text_editor->get_caret_column(0));

	ReplaceBounds bounds = ReplaceBounds::unbounded();
	bool inside_selection = false;
	if (is_selection_only()) {
		result_line = -1;
		result_col = -1;
		inside_selection = _get_selection_bounds(bounds);
	} else {
		text_editor->deselect();
	}

	const int scroll = text_editor->get_v_scroll();
	const String replacement = get_replace_text();
	replace_all_mode = true;
	_restrict_caret_to(inside_selection ? bounds.begin : Point2i(0, 0));
	const int replaced = _replace_matches(replacement, bounds);
	text_editor->end_complex_operation();
	replace_all_mode = false;

	text_editor->set_caret_line(origin.x, false, true, 0, 0);
	text_editor->set_caret_column(origin.y, true, 0);
	if (inside_selection) {
		text_editor->select(bounds.begin.x, bounds.begin.y, bounds.end.x, bounds.end.y, 0);
	}
	text_editor->set_v_scroll(scroll);

	_set_matches_color(replaced > 0);
	matches_label->set_text(vformat(TTR("%d replaced."), replaced));
	member_callable((Object *)text_editor, &Object::connect).call_deferred(SCENE_NAME(text_changed), member_callable(this, &FindReplaceBar::_editor_text_changed), 0U);
	_reset_results();
}

Point2i FindReplaceBar::_get_search_start(FindStep in_step) const {
	CodeEditorRules::SearchContext context;
	context.caret = Point2i(text_editor->get_caret_line(0), text_editor->get_caret_column(0));
	context.has_selection = text_editor->has_selection(0);
	if (context.has_selection) {
		context.selection_begin = Point2i(text_editor->get_selection_from_line(), text_editor->get_selection_from_column());
		context.selection_end = Point2i(text_editor->get_selection_to_line(), text_editor->get_selection_to_column());
	}
	context.selection_only = is_selection_only();
	context.last_match = Point2i(result_line, result_col);
	context.search_length = get_search_text().length();
	return CodeEditorRules::get_search_start(context, in_step);
}

void FindReplaceBar::_update_results_count() {
	const Point2i caret = _get_search_start(FindStep::CURRENT);
	const Point2i anchor(result_line, result_col);
	const bool match_selected = caret == anchor && !is_selection_only() && text_editor->has_selection(0);

	// Stepping from one match to the next only moves the number, no need to count again.
	const bool can_step = match_selected && !needs_to_count_results && result_line != -1 && results_count_to_current > 0;
	if (can_step) {
		const bool backwards = (flags & TextEdit::SEARCH_BACKWARDS) != 0;
		results_count_to_current = CodeEditorRules::step_match_number(results_count_to_current, results_count, backwards);
		return;
	}

	CodeEditorRules::MatchQuery query;
	query.text = get_search_text();
	if (query.text.is_empty()) {
		return;
	}
	query.match_case = is_case_sensitive();
	query.whole_words = is_whole_words();

	CodeEditorRules::MatchCounter counter(query, anchor);
	const int line_count = text_editor->get_line_count();
	for (int line = 0; line < line_count; line++) {
		counter.add_line(line, text_editor->get_line(line));
	}
	needs_to_count_results = !match_selected;
	results_count = counter.get_total();
	results_count_to_current = counter.get_to_anchor();
	if (!match_selected) {
		results_count_to_current = CodeEditorRules::get_match_number_before_caret(results_count_to_current, results_count, caret, anchor);
	}
}

void FindReplaceBar::_set_matches_color(bool in_found) {
	const Color color = in_found ? get_theme_color(SCENE_NAME(font_color), CACHED_NAME("Label")) : get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor));
	matches_label->add_theme_color_override(SCENE_NAME(font_color), color);
}

static String get_matches_message(CodeEditorRules::MatchesText in_kind, int in_total, int in_current) {
	switch (in_kind) {
		case CodeEditorRules::MatchesText::NONE:
			return TTR("No match");
		case CodeEditorRules::MatchesText::TOTAL:
			return vformat(TTRN("%d match", "%d matches", in_total), in_total);
		case CodeEditorRules::MatchesText::POSITION:
			return vformat(TTRN("%d of %d match", "%d of %d matches", in_total), in_current, in_total);
		case CodeEditorRules::MatchesText::HIDDEN:
			break;
	}
	return String();
}

void FindReplaceBar::_update_matches_display() {
	const bool has_query = !search_text->get_text().is_empty();
	const CodeEditorRules::MatchesText kind = CodeEditorRules::get_matches_text(has_query, results_count, results_count_to_current);
	if (kind == CodeEditorRules::MatchesText::HIDDEN) {
		matches_label->hide();
	} else {
		matches_label->show();
		_set_matches_color(results_count > 0);
		matches_label->set_text(get_matches_message(kind, results_count, results_count_to_current));
	}

	const bool no_results = results_count < 1;
	find_prev->set_disabled(no_results);
	find_next->set_disabled(no_results);
	replace->set_disabled(!has_query);
	replace_all->set_disabled(!has_query);
}

bool FindReplaceBar::_is_stepping_blocked() const {
	return is_selection_only() && !replace_all_mode;
}

bool FindReplaceBar::search_current() {
	_update_flags(false);
	const Point2i start = _get_search_start(FindStep::CURRENT);
	return _search(flags, start.x, start.y);
}

bool FindReplaceBar::search_prev() {
	if (_is_stepping_blocked()) {
		return false;
	}
	if (!is_visible()) {
		popup_search(true);
	}
	// Turning round makes the count of the matches before the current one wrong.
	if ((flags & TextEdit::SEARCH_BACKWARDS) == 0) {
		needs_to_count_results = true;
	}
	_update_flags(true);

	// Start in front of the match under the caret, or the match would be found again.
	Point2i start = _get_search_start(FindStep::PREVIOUS);
	start.y -= get_search_text().length();
	if (start.y < 0) {
		start.x = CodeEditorRules::get_previous_line_wrapped(start.x, text_editor->get_line_count());
		start.y = text_editor->get_line(start.x).length();
	}
	return _search(flags, start.x, start.y);
}

bool FindReplaceBar::search_next() {
	if (_is_stepping_blocked()) {
		return false;
	}
	if (!is_visible()) {
		popup_search(true);
	}
	if ((flags & TextEdit::SEARCH_BACKWARDS) != 0) {
		needs_to_count_results = true;
	}
	_update_flags(false);

	const Point2i start = _get_search_start(FindStep::NEXT);
	return _search(flags, start.x, start.y);
}

void FindReplaceBar::_hide_bar() {
	// The text takes the focus first, so hiding the bar does not leave the window without one.
	text_editor->grab_focus();
	text_editor->set_search_text("");
	result_line = -1;
	result_col = -1;
	hide();
}

void FindReplaceBar::_search_options_changed(bool in_pressed) {
	_restart_search();
}

void FindReplaceBar::_editor_text_changed() {
	_reset_results();
	if (!is_visible_in_stage()) {
		return;
	}
	preserve_cursor = true;
	search_current();
	preserve_cursor = false;
}

void FindReplaceBar::_search_text_changed(const String &in_text) {
	_restart_search();
}

void FindReplaceBar::_search_text_submitted(const String &in_text) {
	const bool backwards = Input::get_singleton()->is_key_pressed(Key::SHIFT);
	if (backwards) {
		search_prev();
	} else {
		search_next();
	}
}

void FindReplaceBar::_replace_text_submitted(const String &in_text) {
	if (selection_only->is_pressed() && text_editor->has_selection(0)) {
		_replace_all();
		_hide_bar();
		return;
	}
	_replace();
	if (Input::get_singleton()->is_key_pressed(Key::SHIFT)) {
		search_prev();
	} else {
		search_next();
	}
}

void FindReplaceBar::_replace_button_pressed() {
	_replace();
	search_next();
}

void FindReplaceBar::_toggle_replace_pressed() {
	if (replace_text->is_visible_in_stage()) {
		popup_search(true);
	} else {
		popup_replace();
	}
}

String FindReplaceBar::get_search_text() const {
	return search_text->get_text();
}

String FindReplaceBar::get_replace_text() const {
	return replace_text->get_text();
}

bool FindReplaceBar::is_case_sensitive() const {
	return case_sensitive->is_pressed();
}

bool FindReplaceBar::is_whole_words() const {
	return whole_words->is_pressed();
}

bool FindReplaceBar::is_selection_only() const {
	return selection_only->is_pressed();
}

void FindReplaceBar::_release_text_edit() {
	text_editor->set_search_text(String());
	base_text_editor->remove_find_replace_bar();
	base_text_editor = nullptr;
	text_editor->disconnect(SCENE_NAME(text_changed), member_callable(this, &FindReplaceBar::_editor_text_changed));
	text_editor = nullptr;
}

void FindReplaceBar::set_text_edit(CodeTextEditor *in_text_editor) {
	if (in_text_editor == base_text_editor) {
		return;
	}
	if (base_text_editor) {
		_release_text_edit();
	}
	if (!in_text_editor) {
		return;
	}

	_reset_results();
	base_text_editor = in_text_editor;
	text_editor = base_text_editor->get_text_editor();
	text_editor->connect(SCENE_NAME(text_changed), member_callable(this, &FindReplaceBar::_editor_text_changed));
	_editor_text_changed();
}

void FindReplaceBar::register_members() {
	ClassRegistry::bind_method("_search_current", &FindReplaceBar::search_current);
}

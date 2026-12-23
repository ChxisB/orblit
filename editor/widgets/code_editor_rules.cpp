/**************************************************************************/
/*  code_editor_rules.cpp                                                 */

#include "code_editor_rules.h"

#include "core/math/math_funcs.h"
#include "core/string/char_utils.h"
#include "scene/ui/text_edit.h"

namespace CodeEditorRules {

bool parse_goto_target(const String &in_text, int in_line_count, GotoTarget &out_target) {
	if (in_text.is_empty()) {
		return false;
	}
	const PackedStringArray parts = in_text.split(":");
	const int line = parts[0].to_int() - 1;
	if (line < 0 || line >= in_line_count) {
		return false;
	}
	out_target.line = line;
	out_target.column = parts.size() >= 2 ? parts[1].to_int() - 1 : 0;
	return true;
}

int get_trailing_blank_start(const String &in_line) {
	const int length = in_line.length();
	int end = length;
	while (end > 0 && (in_line[end - 1] == ' ' || in_line[end - 1] == '\t')) {
		--end;
	}
	return end == length ? -1 : end;
}

bool needs_final_newline(const String &in_last_line) {
	return in_last_line.length() > 0 && !in_last_line.ends_with("\n");
}

String change_case_in_range(const String &in_line, int in_from, int in_to, CaseChange in_change) {
	const String picked = in_line.substr(in_from, in_to - in_from);
	String changed;
	switch (in_change) {
		case CaseChange::UPPER:
			changed = picked.to_upper();
			break;
		case CaseChange::LOWER:
			changed = picked.to_lower();
			break;
		case CaseChange::CAPITALIZE:
			changed = picked.capitalize();
			break;
	}
	return in_line.left(in_from) + changed + in_line.substr(in_to);
}

void CommentScan::add_line(bool in_is_empty, bool in_has_comment) {
	all_empty = all_empty && in_is_empty;
	if (!in_is_empty && !in_has_comment) {
		all_commented = false;
	}
}

void IndentScan::add_line(bool in_is_empty, int in_indent) {
	if (!in_is_empty) {
		smallest = MIN(smallest, in_indent);
	}
}

int get_comment_column(const CommentColumnInput &in_input) {
	if (in_input.multiline_selection) {
		return MIN(in_input.smallest_indent, in_input.line_length);
	}
	return in_input.first_text_column;
}

int get_next_bookmark_line(const PackedInt32Array &in_bookmarks, int in_line) {
	if (in_bookmarks.is_empty()) {
		return -1;
	}
	// Past the last bookmark the list starts over.
	int index = 0;
	if (in_line < in_bookmarks[in_bookmarks.size() - 1]) {
		while (index < in_bookmarks.size() && in_bookmarks[index] <= in_line) {
			index++;
		}
	}
	return in_bookmarks[index];
}

int get_previous_bookmark_line(const PackedInt32Array &in_bookmarks, int in_line) {
	if (in_bookmarks.is_empty()) {
		return -1;
	}
	// Before the first bookmark the list starts over from its end.
	int index = in_bookmarks.size() - 1;
	if (in_line > in_bookmarks[0]) {
		while (index >= 0 && in_bookmarks[index] >= in_line) {
			index--;
		}
	}
	return in_bookmarks[index];
}

uint32_t get_search_flags(bool in_whole_words, bool in_match_case, bool in_backwards) {
	uint32_t flags = 0;
	if (in_whole_words) {
		flags |= TextEdit::SEARCH_WHOLE_WORDS;
	}
	if (in_match_case) {
		flags |= TextEdit::SEARCH_MATCH_CASE;
	}
	if (in_backwards) {
		flags |= TextEdit::SEARCH_BACKWARDS;
	}
	return flags;
}

Point2i get_search_start(const SearchContext &in_context, FindStep in_step) {
	if (in_context.has_selection && !in_context.selection_only) {
		return in_step == FindStep::NEXT ? in_context.selection_end : in_context.selection_begin;
	}

	Point2i start = in_context.caret;
	const Point2i &last = in_context.last_match;
	// Searching back from inside the last match finds that match again, not the one before it.
	if (in_step == FindStep::PREVIOUS && start.x == last.x && start.y >= last.y && start.y <= last.y + in_context.search_length) {
		start.y = last.y;
	}
	return start;
}

int get_previous_line_wrapped(int in_line, int in_line_count) {
	return in_line > 0 ? in_line - 1 : in_line_count - 1;
}

MatchCounter::MatchCounter(const MatchQuery &in_query, Point2i in_anchor) :
		query(in_query), anchor(in_anchor) {
	starts_with_symbol = is_symbol(query.text[0]);
	ends_with_symbol = is_symbol(query.text[query.text.length() - 1]);
}

bool MatchCounter::is_whole_word(const String &in_line, int in_column) const {
	const int end = in_column + query.text.length();
	const bool glued_before = !starts_with_symbol && in_column > 0 && !is_symbol(in_line[in_column - 1]);
	const bool glued_after = !ends_with_symbol && end < in_line.length() && !is_symbol(in_line[end]);
	return !glued_before && !glued_after;
}

void MatchCounter::add_line(int in_index, const String &in_line) {
	const int length = query.text.length();
	int column = 0;
	while (true) {
		column = query.match_case ? in_line.find(query.text, column) : in_line.findn(query.text, column);
		if (column == -1) {
			return;
		}
		if (query.whole_words && !is_whole_word(in_line, column)) {
			column += length;
			continue;
		}

		total++;
		if (in_index <= anchor.x && column <= anchor.y) {
			to_anchor = total;
		}
		// Matches that overlap are counted differently searching forwards and backwards. The
		// count agrees with the match that is shown.
		if (in_index == anchor.x && column < anchor.y && column + length > anchor.y) {
			column = anchor.y;
		}
		column += length;
	}
}

int step_match_number(int in_current, int in_total, bool in_backwards) {
	const int stepped = in_current + (in_backwards ? -1 : 1);
	if (stepped > in_total) {
		return stepped - in_total;
	}
	return stepped <= 0 ? in_total : stepped;
}

int get_match_number_before_caret(int in_before, int in_total, Point2i in_caret, Point2i in_anchor) {
	int number = in_before;
	if (in_caret != in_anchor) {
		number -= 1;
	}
	// The caret is after all matches.
	if (number == 0 && in_caret > in_anchor) {
		number = in_total;
	}
	return number;
}

MatchesText get_matches_text(bool in_has_query, int in_total, int in_current) {
	if (!in_has_query || in_total == -1) {
		return MatchesText::HIDDEN;
	}
	if (in_total == 0) {
		return MatchesText::NONE;
	}
	return in_current == -1 ? MatchesText::TOTAL : MatchesText::POSITION;
}

ReplaceBounds ReplaceBounds::unbounded() {
	ReplaceBounds bounds;
	bounds.begin = Point2i(-1, -1);
	bounds.end = Point2i(INT_MAX, INT_MAX);
	return bounds;
}

bool ReplaceBounds::contains(Point2i in_from, Point2i in_to) const {
	return !(in_from < begin || in_to > end);
}

void ReplaceBounds::follow_replacement(Point2i in_match_end, int in_length_change) {
	if (in_match_end.x == end.x) {
		end.y += in_length_change;
	}
}

int get_display_column(const String &in_line, int in_column, int in_indent_size) {
	int column = 0;
	for (int i = 0; i < in_column && i < in_line.size(); i++) {
		column += in_line[i] == '\t' ? in_indent_size - (column % in_indent_size) : 1;
	}
	return column;
}

String format_line_column(Point2i in_display) {
	return itos(in_display.x).lpad(4) + " : " + itos(in_display.y).lpad(3);
}

float get_stepped_zoom(float in_zoom, int in_font_size, float in_step) {
	return in_zoom * (in_font_size + in_step) / in_font_size;
}

float clamp_zoom(float in_zoom) {
	return CLAMP(in_zoom, 0.25f, 3.0f);
}

int get_zoomed_font_size(int in_neutral_size, float in_zoom) {
	return int(Math::round(in_zoom * in_neutral_size));
}

Vector<TagSetting> parse_tag_settings(const String &in_list) {
	Vector<TagSetting> settings;
	for (const String &entry : in_list.split(",")) {
		const Vector<String> parts = entry.split("=");
		if (parts.size() != 1 && parts.size() != 2) {
			continue;
		}
		TagSetting setting;
		setting.tag = parts[0];
		setting.has_value = parts.size() == 2;
		if (setting.has_value) {
			setting.value = parts[1];
		}
		settings.push_back(setting);
	}
	return settings;
}

CompletionText classify_completion_text(const String &in_insert_text) {
	if (in_insert_text.begins_with("\"") || in_insert_text.begins_with("\'")) {
		return CompletionText::STRING;
	}
	if (in_insert_text.begins_with("##") || in_insert_text.begins_with("///")) {
		return CompletionText::DOC_COMMENT;
	}
	if (in_insert_text.begins_with("#") || in_insert_text.begins_with("//")) {
		return CompletionText::COMMENT;
	}
	return CompletionText::PLAIN;
}

} //namespace CodeEditorRules

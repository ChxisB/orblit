/**************************************************************************/
/*  code_editor_rules.h                                                   */

#pragma once

#include "core/containers/vector.h"
#include "core/math/vector2i.h"
#include "core/string/ustring.h"
#include "core/variant/variant.h"

#include <climits>

// The rules of the code editor that need no widget: reading a go to line entry, the line edits
// of the save actions, the comment toggle, the find and replace bookkeeping and the zoom.
// Lines and columns count from zero unless a comment says otherwise. A position is a Point2i
// with the line in x and the column in y, so the plain comparison orders positions in the text.
namespace CodeEditorRules {

// Where a go to line entry points.
struct GotoTarget {
	int line = 0;
	int column = 0;
};

// Reads "line" or "line:column". The user interface counts from one. False when the entry is
// empty or names a line that is not in the text. The column is not checked, the editor clamps it.
[[nodiscard]] bool parse_goto_target(const String &in_text, int in_line_count, GotoTarget &out_target);

// The column where the trailing spaces and tabs of a line start, or -1 when it has none.
[[nodiscard]] int get_trailing_blank_start(const String &in_line);

// The first line of the run of empty lines that ends the text. This is `in_last_line + 1` when the
// last line is not empty. `in_is_empty` answers for a line number.
template <typename IsEmpty>
[[nodiscard]] int get_empty_tail_start(int in_last_line, const IsEmpty &in_is_empty) {
	int line = in_last_line;
	while (line > -1 && in_is_empty(line)) {
		--line;
	}
	return line + 1;
}

// A text that does not end in a line break gets one. An empty last line already is one.
[[nodiscard]] bool needs_final_newline(const String &in_last_line);

enum class CaseChange {
	UPPER,
	LOWER,
	CAPITALIZE,
};

// Changes the case of the columns [in_from, in_to) of a line and returns the whole line.
[[nodiscard]] String change_case_in_range(const String &in_line, int in_from, int in_to, CaseChange in_change);

// Reads the lines of a selection one by one and settles whether the toggle comments them or
// takes the comment off. Lines are fed in order until `is_settled` says the answer is known.
class CommentScan final {
	bool all_commented = true;
	bool all_empty = true;

public:
	// A line with only blanks is skipped. Every other line must have the comment to stay commented.
	void add_line(bool in_is_empty, bool in_has_comment);

	[[nodiscard]] bool is_settled() const { return !all_commented; }
	[[nodiscard]] bool is_all_empty() const { return all_empty; }
	// Empty lines are never counted as commented, so toggling them always adds a comment.
	[[nodiscard]] bool is_commented() const { return all_commented && !all_empty; }
};

// The smallest indent of the lines that have text. A comment on several lines is put at this
// column, so the comment marks line up.
class IndentScan final {
	int smallest = INT_MAX;

public:
	void add_line(bool in_is_empty, int in_indent);

	[[nodiscard]] int get_smallest() const { return smallest == INT_MAX ? 0 : smallest; }
};

struct CommentColumnInput {
	bool multiline_selection = false;
	int smallest_indent = 0;
	int line_length = 0;
	int first_text_column = 0;
};

// The column a comment mark is inserted at.
[[nodiscard]] int get_comment_column(const CommentColumnInput &in_input);

// The bookmark that follows `in_line`, wrapping to the first one. The list is sorted. -1 when
// there are none.
[[nodiscard]] int get_next_bookmark_line(const PackedInt32Array &in_bookmarks, int in_line);
[[nodiscard]] int get_previous_bookmark_line(const PackedInt32Array &in_bookmarks, int in_line);

// The text search flags of TextEdit for the state of the find bar.
[[nodiscard]] uint32_t get_search_flags(bool in_whole_words, bool in_match_case, bool in_backwards);

enum class FindStep {
	CURRENT,
	NEXT,
	PREVIOUS,
};

// What the find bar needs to know of the editor to pick where a search starts.
struct SearchContext {
	Point2i caret;
	bool has_selection = false;
	Point2i selection_begin;
	Point2i selection_end;
	bool selection_only = false;
	Point2i last_match = Point2i(-1, -1);
	int search_length = 0;
};

// Where a search for `in_step` starts. A selection is the place to start from, unless the search
// stays inside the selection, then the caret is used.
[[nodiscard]] Point2i get_search_start(const SearchContext &in_context, FindStep in_step);

// The line before `in_line`, or the last line when `in_line` is the first one.
[[nodiscard]] int get_previous_line_wrapped(int in_line, int in_line_count);

// How a match is looked for in a line.
struct MatchQuery {
	String text;
	bool match_case = false;
	bool whole_words = false;
};

// Counts the matches of a query line by line and numbers the one at or before a position.
class MatchCounter final {
	MatchQuery query;
	Point2i anchor;
	bool starts_with_symbol = false;
	bool ends_with_symbol = false;
	int total = 0;
	int to_anchor = 0;

	[[nodiscard]] bool is_whole_word(const String &in_line, int in_column) const;

public:
	// `in_query.text` must not be empty. `in_anchor` is the current result.
	MatchCounter(const MatchQuery &in_query, Point2i in_anchor);

	void add_line(int in_index, const String &in_line);

	[[nodiscard]] int get_total() const { return total; }
	[[nodiscard]] int get_to_anchor() const { return to_anchor; }
};

// Moves the number of the current match by one, wrapping at both ends. `in_current` counts from one.
[[nodiscard]] int step_match_number(int in_current, int in_total, bool in_backwards);

// The number of the match before the caret when the caret is not on a match, counted so the
// match before it is the current one. `in_before` is the count of the matches up to the anchor.
[[nodiscard]] int get_match_number_before_caret(int in_before, int in_total, Point2i in_caret, Point2i in_anchor);

enum class MatchesText {
	HIDDEN,
	NONE,
	TOTAL,
	POSITION,
};

// What the label with the number of matches says.
[[nodiscard]] MatchesText get_matches_text(bool in_has_query, int in_total, int in_current);

// The part of a selection that a replace may touch. It grows and shrinks with each replacement on
// its last line.
struct ReplaceBounds {
	Point2i begin;
	Point2i end;

	// Bounds that no match is outside of, for a replace that is not limited to a selection.
	[[nodiscard]] static ReplaceBounds unbounded();

	[[nodiscard]] bool contains(Point2i in_from, Point2i in_to) const;
	void follow_replacement(Point2i in_match_end, int in_length_change);
};

// The column of a position on the screen, where a tab counts up to the next tab stop.
[[nodiscard]] int get_display_column(const String &in_line, int in_column, int in_indent_size);

// The text of the line and column button.
[[nodiscard]] String format_line_column(Point2i in_display);

// A zoom made by one step of the font size. A negative step zooms out.
[[nodiscard]] float get_stepped_zoom(float in_zoom, int in_font_size, float in_step);
[[nodiscard]] float clamp_zoom(float in_zoom);
[[nodiscard]] int get_zoomed_font_size(int in_neutral_size, float in_zoom);

// One entry of a list like "calt=0,liga". A tag without a value is switched on.
struct TagSetting {
	String tag;
	String value;
	bool has_value = false;
};

[[nodiscard]] Vector<TagSetting> parse_tag_settings(const String &in_list);

enum class CompletionText {
	PLAIN,
	STRING,
	DOC_COMMENT,
	COMMENT,
};

// What a completion option inserts, for the color it is drawn in.
[[nodiscard]] CompletionText classify_completion_text(const String &in_insert_text);

} //namespace CodeEditorRules

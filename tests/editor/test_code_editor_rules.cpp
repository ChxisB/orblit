/**************************************************************************/
/*  test_code_editor_rules.cpp                                            */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_code_editor_rules)

#ifdef TOOLS_ENABLED

#include "editor/widgets/code_editor_rules.h"
#include "scene/ui/text_edit.h"

namespace TestCodeEditorRules {

using namespace CodeEditorRules;

TEST_CASE("[Editor][CodeEditorRules] A go to line entry counts from one") {
	GotoTarget target;
	REQUIRE(parse_goto_target("3", 5, target));
	CHECK(target.line == 2);
	CHECK(target.column == 0);
	REQUIRE(parse_goto_target("5:4", 5, target));
	CHECK(target.line == 4);
	CHECK(target.column == 3);
	CHECK_FALSE(parse_goto_target("", 5, target));
	CHECK_FALSE(parse_goto_target("0", 5, target));
	CHECK_FALSE(parse_goto_target("6", 5, target));
}

TEST_CASE("[Editor][CodeEditorRules] Trailing blanks and the empty tail are found") {
	CHECK(get_trailing_blank_start("ab \t ") == 2);
	CHECK(get_trailing_blank_start("   ") == 0);
	CHECK(get_trailing_blank_start("ab") == -1);
	CHECK(get_trailing_blank_start("") == -1);

	const auto from_two = [](int in_line) { return in_line >= 2; };
	CHECK(get_empty_tail_start(4, from_two) == 2);
	CHECK(get_empty_tail_start(1, from_two) == 2);
	CHECK(get_empty_tail_start(3, [](int) { return true; }) == 0);

	CHECK(needs_final_newline("a"));
	CHECK_FALSE(needs_final_newline(""));
}

TEST_CASE("[Editor][CodeEditorRules] A case change keeps the rest of the line") {
	CHECK(change_case_in_range("abc def", 0, 3, CaseChange::UPPER) == "ABC def");
	CHECK(change_case_in_range("ABC DEF", 4, 7, CaseChange::LOWER) == "ABC def");
	CHECK(change_case_in_range("x hello_world y", 2, 13, CaseChange::CAPITALIZE) == "x Hello World y");
}

TEST_CASE("[Editor][CodeEditorRules] A selection stays commented only when every text line is") {
	CommentScan scan;
	CHECK_FALSE(scan.is_commented());
	scan.add_line(true, false);
	CHECK(scan.is_all_empty());
	CHECK_FALSE(scan.is_commented());
	scan.add_line(false, true);
	CHECK(scan.is_commented());
	CHECK_FALSE(scan.is_settled());
	scan.add_line(false, false);
	CHECK(scan.is_settled());
	CHECK_FALSE(scan.is_commented());
}

TEST_CASE("[Editor][CodeEditorRules] The comment column lines up the marks") {
	IndentScan indents;
	CHECK(indents.get_smallest() == 0);
	indents.add_line(true, 0);
	indents.add_line(false, 6);
	indents.add_line(false, 2);
	CHECK(indents.get_smallest() == 2);

	CHECK(get_comment_column({ true, 2, 10, 4 }) == 2);
	CHECK(get_comment_column({ true, 8, 3, 0 }) == 3);
	CHECK(get_comment_column({ false, 2, 10, 4 }) == 4);
}

TEST_CASE("[Editor][CodeEditorRules] Bookmarks wrap at both ends") {
	const PackedInt32Array marks = { 2, 5, 9 };
	CHECK(get_next_bookmark_line(marks, 0) == 2);
	CHECK(get_next_bookmark_line(marks, 2) == 5);
	CHECK(get_next_bookmark_line(marks, 9) == 2);
	CHECK(get_previous_bookmark_line(marks, 9) == 5);
	CHECK(get_previous_bookmark_line(marks, 2) == 9);
	CHECK(get_next_bookmark_line(PackedInt32Array(), 0) == -1);
	CHECK(get_previous_bookmark_line(PackedInt32Array(), 0) == -1);
}

TEST_CASE("[Editor][CodeEditorRules] A search starts at the selection or the caret") {
	CHECK(get_search_flags(false, false, false) == 0);
	CHECK(get_search_flags(true, true, true) == (TextEdit::SEARCH_WHOLE_WORDS | TextEdit::SEARCH_MATCH_CASE | TextEdit::SEARCH_BACKWARDS));

	SearchContext context;
	context.caret = Point2i(1, 7);
	context.has_selection = true;
	context.selection_begin = Point2i(1, 2);
	context.selection_end = Point2i(1, 7);
	CHECK(get_search_start(context, FindStep::NEXT) == Point2i(1, 7));
	CHECK(get_search_start(context, FindStep::PREVIOUS) == Point2i(1, 2));
	CHECK(get_search_start(context, FindStep::CURRENT) == Point2i(1, 2));

	context.selection_only = true;
	context.last_match = Point2i(1, 5);
	context.search_length = 3;
	CHECK(get_search_start(context, FindStep::NEXT) == Point2i(1, 7));
	CHECK(get_search_start(context, FindStep::PREVIOUS) == Point2i(1, 5));

	CHECK(get_previous_line_wrapped(3, 5) == 2);
	CHECK(get_previous_line_wrapped(0, 5) == 4);
}

static MatchCounter count_in(const MatchQuery &in_query, const String &in_line, int in_anchor_column) {
	MatchCounter counter(in_query, Point2i(0, in_anchor_column));
	counter.add_line(0, in_line);
	return counter;
}

TEST_CASE("[Editor][CodeEditorRules] Matches are counted up to the anchor") {
	CHECK(count_in({ "ab", false, false }, "ab AB ab", 3).get_total() == 3);
	CHECK(count_in({ "ab", false, false }, "ab AB ab", 3).get_to_anchor() == 2);
	CHECK(count_in({ "ab", true, false }, "ab AB ab", 3).get_total() == 2);
	CHECK(count_in({ "ab", false, true }, "ab abc cab (ab)", 0).get_total() == 2);
	CHECK(count_in({ "(a", false, true }, "x(a b", 0).get_total() == 1);
	// The count starts again at an anchor inside a match, so it agrees with the match shown.
	CHECK(count_in({ "aa", false, false }, "aaaa", 0).get_total() == 2);
	CHECK(count_in({ "aa", false, false }, "aaaa", 1).get_total() == 1);
}

TEST_CASE("[Editor][CodeEditorRules] The match number wraps and reads as text") {
	CHECK(step_match_number(3, 3, false) == 1);
	CHECK(step_match_number(1, 3, true) == 3);
	CHECK(step_match_number(1, 3, false) == 2);

	CHECK(get_match_number_before_caret(2, 3, Point2i(0, 4), Point2i(0, 4)) == 2);
	CHECK(get_match_number_before_caret(2, 3, Point2i(0, 9), Point2i(0, 4)) == 1);
	CHECK(get_match_number_before_caret(1, 3, Point2i(0, 9), Point2i(0, 4)) == 3);

	CHECK(get_matches_text(false, 2, 1) == MatchesText::HIDDEN);
	CHECK(get_matches_text(true, -1, 1) == MatchesText::HIDDEN);
	CHECK(get_matches_text(true, 0, 1) == MatchesText::NONE);
	CHECK(get_matches_text(true, 2, -1) == MatchesText::TOTAL);
	CHECK(get_matches_text(true, 2, 1) == MatchesText::POSITION);
}

TEST_CASE("[Editor][CodeEditorRules] A replace stays inside the selection as it moves") {
	CHECK(ReplaceBounds::unbounded().contains(Point2i(0, 0), Point2i(900, 900)));

	ReplaceBounds bounds;
	bounds.begin = Point2i(1, 2);
	bounds.end = Point2i(3, 4);
	CHECK(bounds.contains(Point2i(1, 2), Point2i(3, 4)));
	CHECK_FALSE(bounds.contains(Point2i(1, 1), Point2i(2, 0)));
	CHECK_FALSE(bounds.contains(Point2i(3, 3), Point2i(3, 5)));
	bounds.follow_replacement(Point2i(2, 8), 5);
	CHECK(bounds.end == Point2i(3, 4));
	bounds.follow_replacement(Point2i(3, 2), 5);
	CHECK(bounds.end == Point2i(3, 9));
}

TEST_CASE("[Editor][CodeEditorRules] Positions and zoom read as the status bar shows them") {
	CHECK(get_display_column("\ta\tb", 1, 4) == 4);
	CHECK(get_display_column("\ta\tb", 3, 4) == 8);
	CHECK(get_display_column("ab", 9, 4) == 3);
	CHECK(format_line_column(Point2i(7, 12)) == "   7 :  12");

	CHECK(get_stepped_zoom(1.0f, 10, 1.0f) == doctest::Approx(1.1f));
	CHECK(get_stepped_zoom(1.0f, 10, -1.0f) == doctest::Approx(0.9f));
	CHECK(clamp_zoom(0.1f) == 0.25f);
	CHECK(clamp_zoom(9.0f) == 3.0f);
	CHECK(clamp_zoom(1.5f) == 1.5f);
	CHECK(get_zoomed_font_size(14, 1.5f) == 21);
}

TEST_CASE("[Editor][CodeEditorRules] A tag list and a completion are read") {
	const Vector<TagSetting> tags = parse_tag_settings("calt=0,liga,a=b=c");
	REQUIRE(tags.size() == 2);
	CHECK(tags[0].tag == "calt");
	CHECK(tags[0].has_value);
	CHECK(tags[0].value == "0");
	CHECK(tags[1].tag == "liga");
	CHECK_FALSE(tags[1].has_value);

	CHECK(classify_completion_text("\"a\"") == CompletionText::STRING);
	CHECK(classify_completion_text("'a'") == CompletionText::STRING);
	CHECK(classify_completion_text("## a") == CompletionText::DOC_COMMENT);
	CHECK(classify_completion_text("/// a") == CompletionText::DOC_COMMENT);
	CHECK(classify_completion_text("# a") == CompletionText::COMMENT);
	CHECK(classify_completion_text("// a") == CompletionText::COMMENT);
	CHECK(classify_completion_text("a") == CompletionText::PLAIN);
}

} //namespace TestCodeEditorRules

#endif // TOOLS_ENABLED

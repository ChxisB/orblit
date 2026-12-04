/**************************************************************************/
/*  test_code_edit_folding.cpp                                            */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_code_edit_folding)

#ifndef ADVANCED_GUI_DISABLED

#include "scene/ui/code_edit.h"
#include "tests/scene/code_edit_rows.h"
#include "tests/scene/text_edit_checks.h"

namespace TestCodeEditFolding {

using namespace CodeEditRows;

using Lines = Vector<int>;

// A delimiter with an empty end key runs to the end of the line.
struct DelimiterSpec {
	bool is_comment;
	const char *start;
	const char *end;
};

const DelimiterSpec HASH_COMMENT = { true, "#", "" };
const DelimiterSpec SLASH_COMMENT = { true, "//", "" };
const DelimiterSpec BLOCK_COMMENT = { true, "/*", "*/" };
const DelimiterSpec APOSTROPHE_STRING = { false, "'", "" };
const DelimiterSpec QUOTED_STRING = { false, "\"", "\"" };

void use_delimiters(CodeEdit *in_edit, const Vector<DelimiterSpec> &in_specs) {
	in_edit->clear_string_delimiters();
	in_edit->clear_comment_delimiters();
	for (const DelimiterSpec &spec : in_specs) {
		if (spec.is_comment) {
			in_edit->add_comment_delimiter(spec.start, spec.end);
		} else {
			in_edit->add_string_delimiter(spec.start, spec.end);
		}
	}
}

// A new CodeEdit has default string delimiters. Folding depends on which lines
// are strings or comments, so each test starts with none and names the ones it uses.
class FoldingCodeEdit final {
	StagedCodeEdit staged;

public:
	FoldingCodeEdit() {
		staged.get()->set_line_folding_enabled(true);
		use_delimiters(staged.get(), {});
	}

	CodeEdit *get() const { return staged.get(); }
};

bool is_hidden(const CodeEdit *in_edit, int in_line) {
	return in_edit->get_visible_line_count_in_range(in_line, in_line) == 0;
}

Lines foldable_lines(const CodeEdit *in_edit) {
	Lines result;
	for (int i = 0; i < in_edit->get_line_count(); i++) {
		if (in_edit->can_fold_line(i)) {
			result.push_back(i);
		}
	}
	return result;
}

Lines folded_lines(const CodeEdit *in_edit) {
	Lines result;
	for (int line : in_edit->get_folded_lines()) {
		result.push_back(line);
	}
	return result;
}

// Describes the lines after `in_header` up to `in_last_hidden` as the only
// hidden ones. With `in_last_hidden` equal to `in_header` nothing is hidden.
void expect_fold(const CodeEdit *in_edit, int in_header, int in_last_hidden) {
	const int line_count = in_edit->get_line_count();
	for (int i = 0; i < line_count; i++) {
		INFO("line " << i);
		CHECK(is_hidden(in_edit, i) == (i > in_header && i <= in_last_hidden));
	}

	const bool is_folded = in_last_hidden > in_header;
	CHECK(folded_lines(in_edit) == (is_folded ? Lines{ in_header } : Lines{}));
	CHECK(in_edit->is_line_folded(in_header) == is_folded);

	if (in_header + 1 < line_count) {
		const int has_visible_line_after = in_last_hidden + 1 < line_count ? 1 : 0;
		CHECK(in_edit->get_next_visible_line_offset_from(in_header + 1, 1) == in_last_hidden - in_header + has_visible_line_after);
	}
}

// One text, which lines of it can fold, and what folding one line hides.
struct FoldRow {
	const char *name;
	Vector<DelimiterSpec> delimiters;
	String text;
	Lines foldable;
	int target; // The line to fold, or -1 to only check which lines can fold.
	int last_hidden; // The last line that folding the target hides.
};

void run_fold_row(CodeEdit *in_edit, const FoldRow &in_row) {
	INFO("row: " << in_row.name);
	use_delimiters(in_edit, in_row.delimiters);
	in_edit->set_text(in_row.text);
	CHECK(foldable_lines(in_edit) == in_row.foldable);

	for (int i = 0; i < in_edit->get_line_count(); i++) {
		if (!in_row.foldable.has(i)) {
			in_edit->fold_line(i);
		}
	}
	expect_fold(in_edit, 0, 0);

	if (in_row.target < 0) {
		return;
	}
	in_edit->fold_line(in_row.target);
	expect_fold(in_edit, in_row.target, in_row.last_hidden);
	in_edit->unfold_line(in_row.target);
	expect_fold(in_edit, in_row.target, in_row.target);
}

template <typename Rows>
void run_fold_rows(CodeEdit *in_edit, const Rows &in_rows) {
	for (const FoldRow &row : in_rows) {
		run_fold_row(in_edit, row);
	}
}

TEST_CASE("[Stage][CodeEdit] folding is off until it is enabled") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_text("line1\n\tline2");
	CHECK_FALSE(edit->is_line_folding_enabled());
	CHECK_FALSE(edit->can_fold_line(0));
	edit->fold_line(0);
	CHECK_FALSE(edit->is_line_folded(0));

	edit->set_line_folding_enabled(true);
	CHECK(edit->is_line_folding_enabled());
	CHECK(edit->can_fold_line(0));

	edit->set_line_folding_enabled(false);
	CHECK_FALSE(edit->is_line_folding_enabled());
	CHECK_FALSE(edit->can_fold_line(0));
}

TEST_CASE("[Stage][CodeEdit] lines outside the text are ignored") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();
	edit->set_text("line1\n\tline2");

	MUTE_ERROR_PRINTING
	for (int line : { -1, 2 }) {
		INFO("line " << line);
		CHECK_FALSE(edit->can_fold_line(line));
		CHECK_FALSE(edit->is_line_folded(line));
		CHECK(edit->get_folded_line_header(line) == 0);
		edit->fold_line(line);
		edit->toggle_foldable_line(line);
		edit->unfold_line(line);
	}
	UNMUTE_ERROR_PRINTING
	expect_fold(edit, 0, 0);
}

const FoldRow INDENT_ROWS[] = {
	{ "no line is indented", {}, "line1\nline2\nline3", {}, -1, -1 },
	{ "every line has the same indent", {}, "\tline1\n\tline2\n\tline3", {}, -1, -1 },
	{ "one indented line", {}, "line1\n\tline2\nline3", { 0 }, 0, 1 },
	{ "indented line at the end of the text", {}, "line1\n\tline2", { 0 }, 0, 1 },
	{ "spaces count as indent", {}, "line1\n    line2\nline3", { 0 }, 0, 1 },
	{ "blank lines after the block stay visible", {}, "line1\n\tline2\n\n\nline3", { 0 }, 0, 1 },
	{ "blank lines inside the block are hidden", {}, "line1\n\tline2\n\n\n\ttest\n\nline3", { 0 }, 0, 4 },
	{ "a line of whitespace is skipped", {}, "line1\n\t\n\tline3\nline4", { 0 }, 0, 2 },
	{ "a block of deeper indent", {}, "line1\n\t\tline2\n\tline3\nline4", { 0 }, 0, 2 },
	{ "the outer block of two levels", {}, "line1\n\tline2\n\t\tline3\nline4", { 0, 1 }, 0, 2 },
	{ "the inner block of two levels", {}, "line1\n\tline2\n\t\tline3\nline4", { 0, 1 }, 1, 2 },
	{ "the first of two blocks", {}, "head1\n\tbody1\nhead2\n\tbody2", { 0, 2 }, 0, 1 },
	{ "the second of two blocks", {}, "head1\n\tbody1\nhead2\n\tbody2", { 0, 2 }, 2, 3 },
};

TEST_CASE("[Stage][CodeEdit] a line folds when the lines after it are indented deeper") {
	FoldingCodeEdit folding;
	run_fold_rows(folding.get(), INDENT_ROWS);
}

// In these rows "{" stands for the start key of a delimiter and "}" for its end key.
struct DelimitedRow {
	const char *name;
	String text;
	Lines foldable;
	int target;
	int last_hidden;
};

// Comments and strings follow the same folding rules, so each row runs for both.
struct DelimiterFlavor {
	const char *name;
	DelimiterSpec line_delimiter;
	DelimiterSpec block_delimiter;
};

const DelimiterFlavor FLAVORS[] = {
	{ "comment", HASH_COMMENT, BLOCK_COMMENT },
	{ "string", APOSTROPHE_STRING, QUOTED_STRING },
};

FoldRow fold_row_with(const DelimitedRow &in_row, const DelimiterSpec &in_delimiter) {
	return { in_row.name, { in_delimiter }, in_row.text.replace("{", in_delimiter.start).replace("}", in_delimiter.end), in_row.foldable, in_row.target, in_row.last_hidden };
}

template <typename Rows>
void run_delimited_rows(CodeEdit *in_edit, const Rows &in_rows, const DelimiterSpec &in_delimiter) {
	for (const DelimitedRow &row : in_rows) {
		run_fold_row(in_edit, fold_row_with(row, in_delimiter));
	}
}

const DelimitedRow LINE_DELIMITED_ROWS[] = {
	{ "two delimited lines", "{line1\n{\tline2", { 0 }, 0, 1 },
	{ "three delimited lines", "{line1\n{line2\n{line3\nline4", { 0 }, 0, 2 },
	{ "a single delimited line", "{line1\nline2", {}, -1, -1 },
	{ "the delimiter follows code", "test {line1\n{\tline2", {}, -1, -1 },
	{ "code follows the delimited line", "{line1\ntest {\tline2", {}, -1, -1 },
	{ "delimited lines inside an indented block", "test\n\tline1\n{line1\n{line2\n\ttest", { 0, 2 }, 0, 4 },
	{ "delimited lines after an indented block stay visible", "test\n\tline1\n{line1\n{line2\nend", { 0, 2 }, 0, 1 },
	{ "a delimited line after the block", "line1\n\tline2\n{test", { 0 }, 0, 1 },
	{ "a delimited line between the block and its end", "line1\n{test\n\tline2\nline3", { 0 }, 0, 2 },
	{ "a delimited line after a deeper block", "\tline1\n\t\tline2\n{test", { 0 }, 0, 1 },
	{ "a delimited line inside a deeper block", "\tline1\n{test\n\t\tline2\nline3", { 0 }, 0, 2 },
};

TEST_CASE("[Stage][CodeEdit] delimited lines fold as one block") {
	FoldingCodeEdit folding;
	for (const DelimiterFlavor &flavor : FLAVORS) {
		INFO("flavor: " << flavor.name);
		run_delimited_rows(folding.get(), LINE_DELIMITED_ROWS, flavor.line_delimiter);
	}
}

const DelimitedRow BLOCK_DELIMITED_ROWS[] = {
	{ "a block over two lines", "{line1\n\tline2}\nline3", { 0 }, 0, 1 },
	{ "a block over three lines", "{line1\nline2\nline3}\nline4", { 0 }, 0, 2 },
	{ "a block that ends before the last line", "{line1\nline2}\ntest", { 0 }, 0, 1 },
	{ "the block starts after code", "test {line1\n\tline2}", {}, -1, -1 },
	{ "code follows the end of the block", "{line1\n\tline2} test", {}, -1, -1 },
	{ "a block inside an indented block", "test\n\tline1\n{line1\nline2}\n\ttest", { 0, 2 }, 0, 4 },
	{ "a block after an indented block stays visible", "test\n\tline1\n{line1\nline2}\nend", { 0, 2 }, 0, 1 },
};

TEST_CASE("[Stage][CodeEdit] a block delimiter folds from its first line to its last") {
	FoldingCodeEdit folding;
	for (const DelimiterFlavor &flavor : FLAVORS) {
		INFO("flavor: " << flavor.name);
		run_delimited_rows(folding.get(), BLOCK_DELIMITED_ROWS, flavor.block_delimiter);
	}
}

const FoldRow REGION_ADJACENT_ROWS[] = {
	{ "a comment line above a region start", { HASH_COMMENT }, "#line0\n#region a\nnothing\n#line3\n#endregion", { 1 }, 1, 4 },
	{ "comments below a region start fold on their own", { HASH_COMMENT }, "#line0\n#line1\n#region a\n#line3\n#line4\nnothing\n#endregion", { 0, 2, 3 }, 3, 4 },
	{ "a comment block stops at a region start", { HASH_COMMENT }, "#line0\n#line1\n#region a\n#line3\n#line4\nnothing\n#endregion", { 0, 2, 3 }, 0, 1 },
	{ "comments below a region end fold on their own", { HASH_COMMENT }, "#region a\nnothing\n#line2\n#line3\n#endregion\n#line5\n#line6", { 0, 2, 5 }, 5, 6 },
	{ "a comment block stops at a region end", { HASH_COMMENT }, "#region a\nnothing\n#line2\n#line3\n#endregion\n#line5\n#line6", { 0, 2, 5 }, 2, 3 },
	{ "a block comment holds a region tag", { HASH_COMMENT, BLOCK_COMMENT }, "/*\nnothing\n#region a\n*/\n#endregion", { 0, 2 }, 0, 3 },
};

TEST_CASE("[Stage][CodeEdit] comments next to region tags fold without crossing the tags") {
	FoldingCodeEdit folding;
	run_fold_rows(folding.get(), REGION_ADJACENT_ROWS);
}

const FoldRow REGION_ROWS[] = {
	{ "a region with an end tag", { HASH_COMMENT }, "#region region_name\nline2\nline3\n#endregion\nvisible line", { 0 }, 0, 3 },
	{ "a region with a slash comment tag", { SLASH_COMMENT }, "//region region_name\nline2\n//endregion\nvisible line", { 0 }, 0, 2 },
	{ "a region without an end tag", { HASH_COMMENT }, "#region region_name\nline2\nline3\n#bad_end_tag\nvisible line", {}, -1, -1 },
	{ "an inner region folds when the outer one has no end", { HASH_COMMENT }, "#region without end\n#region region2\nline3\n#endregion\n#no_end", { 1 }, 1, 3 },
	{ "the inner of two regions", { HASH_COMMENT }, "#region region1\n#region region2\nline3\n#endregion\n#endregion", { 0, 1 }, 1, 3 },
	{ "the outer of two regions", { HASH_COMMENT }, "#region region1\n#region region2\nline3\n#endregion\n#endregion", { 0, 1 }, 0, 4 },
	{ "tags inside a string are not region tags", { HASH_COMMENT, QUOTED_STRING }, "#region region_name1\nline2\n\"\n#region region_name2\n#endregion\n\"\n#endregion\nvisible", { 0, 2 }, 0, 6 },
	{ "the string that holds the tags folds on its own", { HASH_COMMENT, QUOTED_STRING }, "#region region_name1\nline2\n\"\n#region region_name2\n#endregion\n\"\n#endregion\nvisible", { 0, 2 }, 2, 5 },
};

TEST_CASE("[Stage][CodeEdit] a region folds from its start tag to its end tag") {
	FoldingCodeEdit folding;
	run_fold_rows(folding.get(), REGION_ROWS);
}

TEST_CASE("[Stage][CodeEdit] a folded region is marked and unfolding any line of it unfolds all") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();
	use_delimiters(edit, { HASH_COMMENT });
	edit->set_text("#region region\ninside\nline3\n#endregion\nvisible");

	const Color unmarked(0, 0, 0, 0);
	CHECK(edit->get_line_background_color(0) == unmarked);
	edit->fold_line(0);
	expect_fold(edit, 0, 3);
	CHECK(edit->get_line_background_color(0) != unmarked);

	edit->unfold_line(1);
	expect_fold(edit, 0, 0);
	CHECK(edit->get_line_background_color(0) == unmarked);
}

TEST_CASE("[Stage][CodeEdit] a folded line cannot fold again") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();
	edit->set_text("line1\n\tline2\n\t\tline3\nline4");

	edit->fold_line(0);
	CHECK_FALSE(edit->can_fold_line(0));
	CHECK_FALSE(edit->can_fold_line(1));
	edit->fold_line(0);
	edit->fold_line(1);
	expect_fold(edit, 0, 2);
}

TEST_CASE("[Stage][CodeEdit] folding the outer block swallows an inner fold") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();
	edit->set_text("line1\n\tline2\n\t\tline3\nline4");

	edit->fold_line(1);
	expect_fold(edit, 1, 2);
	edit->fold_line(0);
	expect_fold(edit, 0, 2);

	CHECK(edit->get_folded_lines_bind().size() == 1);
	CHECK(int(edit->get_folded_lines_bind()[0]) == 0);

	// The inner fold is not remembered, so unfolding the outer one shows everything.
	edit->unfold_line(0);
	expect_fold(edit, 0, 0);
}

TEST_CASE("[Stage][CodeEdit] unfolding from a hidden line unfolds the whole fold") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();
	edit->set_text("line1\n\tline2\n\t\tline3\nline4");

	for (int hidden_line : { 1, 2 }) {
		INFO("line " << hidden_line);
		edit->fold_line(1);
		edit->fold_line(0);
		expect_fold(edit, 0, 2);
		edit->unfold_line(hidden_line);
		expect_fold(edit, 0, 0);
	}
}

TEST_CASE("[Stage][CodeEdit] unfolding a line that is not folded changes nothing") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();
	edit->set_text("head1\n\tbody1\nhead2\n\tbody2");

	edit->fold_line(0);
	edit->unfold_line(2);
	edit->unfold_line(3);
	expect_fold(edit, 0, 1);
	CHECK(folded_lines(edit) == Lines{ 0 });
}

struct FoldAllRow {
	const char *name;
	String text;
	Lines folded;
};

const FoldAllRow FOLD_ALL_ROWS[] = {
	{ "nothing is indented", "a\nb\nc", {} },
	{ "one block", "line1\n\tline2\nline3", { 0 } },
	{ "nested blocks fold at the outer level", "line1\n\tline2\n\t\tline3\nline4", { 0 } },
	{ "separate blocks each fold", "head1\n\tbody1\nhead2\n\tbody2", { 0, 2 } },
	{ "a block after a nested one", "a\n\tb\n\t\tc\nd\n\te", { 0, 3 } },
};

TEST_CASE("[Stage][CodeEdit] fold all lines folds every top level block") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();

	for (const FoldAllRow &row : FOLD_ALL_ROWS) {
		INFO("row: " << row.name);
		edit->set_text(row.text);
		edit->fold_all_lines();
		CHECK(folded_lines(edit) == row.folded);
		CHECK(edit->get_folded_lines_bind().size() == row.folded.size());

		edit->unfold_all_lines();
		expect_fold(edit, 0, 0);
	}
}

TEST_CASE("[Stage][CodeEdit] toggling a line folds it and then unfolds it") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();
	edit->set_text("line1\n\tline2\nline3");

	edit->toggle_foldable_line(0);
	expect_fold(edit, 0, 1);
	edit->toggle_foldable_line(0);
	expect_fold(edit, 0, 0);

	edit->toggle_foldable_line(2);
	expect_fold(edit, 0, 0);
}

TEST_CASE("[Stage][CodeEdit] a hidden line reports the header of its fold") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();
	edit->set_text("a\n\tb\n\t\tc\nd\n\te\nf");

	for (int i = 0; i < edit->get_line_count(); i++) {
		CHECK(edit->get_folded_line_header(i) == i);
	}

	edit->fold_all_lines();
	const int headers[] = { 0, 0, 0, 3, 3, 5 };
	for (int i = 0; i < edit->get_line_count(); i++) {
		INFO("line " << i);
		CHECK(edit->get_folded_line_header(i) == headers[i]);
	}
}

const char *const FOLD_CARET_TEXT = "test\n\tline1\n\t\tline 2\nafter";

struct CollapseRow {
	const char *name;
	Carets before;
	Carets after;
};

const CollapseRow COLLAPSE_ROWS[] = {
	{ "carets inside the fold join at the end of the header", { Caret::at(1, 0), Caret::at(1, 3), Caret::at(2, 8), Caret::selecting(2, 0, 2, 1) }, { Caret::at(0, 4) } },
	{ "a caret on the header stays", { Caret::at(0, 2) }, { Caret::at(0, 2) } },
	{ "a caret at the end of the header stays", { Caret::at(0, 4) }, { Caret::at(0, 4) } },
	{ "a caret after the fold stays", { Caret::at(3, 2) }, { Caret::at(3, 2) } },
	{ "carets outside the fold stay", { Caret::at(0, 1), Caret::at(1, 3), Caret::at(3, 2) }, { Caret::at(0, 1), Caret::at(0, 4), Caret::at(3, 2) } },
};

TEST_CASE("[Stage][CodeEdit] folding moves the carets that would be hidden") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();

	for (const CollapseRow &row : COLLAPSE_ROWS) {
		INFO("row: " << row.name);
		edit->set_text(FOLD_CARET_TEXT);
		put_carets(edit, row.before);
		edit->fold_line(0);
		CHECK(edit->is_line_folded(0));
		expect_carets(edit, row.after);
	}
}

TEST_CASE("[Stage][CodeEdit] undoing an edit unfolds the line that holds the caret") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();
	edit->set_text("test\n\tline1");
	put_carets(edit, { Caret::selecting(1, 1, 1, 2) });
	edit->duplicate_selection();
	expect_state(edit, "test\n\tlline1", { Caret::selecting(1, 2, 1, 3) });

	edit->fold_line(0);
	expect_fold(edit, 0, 1);
	expect_carets(edit, { Caret::at(0, 4) });

	edit->undo();
	expect_state(edit, "test\n\tline1", { Caret::selecting(1, 1, 1, 2) });
	expect_fold(edit, 0, 0);

	// Redoing puts the caret back on the line but does not fold it again.
	edit->redo();
	expect_state(edit, "test\n\tlline1", { Caret::selecting(1, 2, 1, 3) });
	expect_fold(edit, 0, 0);
}

struct SelectionActionRow {
	const char *name;
	void (*action)(CodeEdit *);
	Carets after;
};

const SelectionActionRow SELECTION_ACTION_ROWS[] = {
	{ "adding the next occurrence", [](CodeEdit *in_edit) { in_edit->add_selection_for_next_occurrence(); }, { Caret::selecting(0, 0, 0, 4), Caret::selecting(1, 7, 1, 11) } },
	{ "skipping to the next occurrence", [](CodeEdit *in_edit) { in_edit->skip_selection_for_next_occurrence(); }, { Caret::selecting(1, 7, 1, 11) } },
};

TEST_CASE("[Stage][CodeEdit] selecting the next occurrence unfolds the line it moves to") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();

	for (const SelectionActionRow &row : SELECTION_ACTION_ROWS) {
		INFO("row: " << row.name);
		edit->set_text("test\n\tline1 test\n\t\tline 2\ntest2");
		put_carets(edit, { Caret::selecting(0, 0, 0, 4) });
		edit->fold_line(0);
		expect_fold(edit, 0, 2);

		row.action(edit);
		expect_carets(edit, row.after);
		expect_fold(edit, 0, 0);
	}
}

struct ToggleRow {
	const char *name;
	Carets carets;
	Lines folded_before;
	Lines folded_after;
	Carets carets_after;
};

const ToggleRow TOGGLE_ROWS[] = {
	{ "a caret on a foldable line folds it", { Caret::at(0, 1) }, {}, { 0 }, { Caret::at(0, 1) } },
	{ "a caret on a folded line unfolds it", { Caret::at(0, 1) }, { 0 }, {}, { Caret::at(0, 1) } },
	{ "a caret on a line that cannot fold does nothing", { Caret::at(1, 2) }, {}, {}, { Caret::at(1, 2) } },
	{ "each caret toggles its own line", { Caret::at(0, 1), Caret::at(2, 0) }, { 0 }, { 2 }, { Caret::at(0, 1), Caret::at(2, 0) } },
	{ "two carets on one line toggle it once", { Caret::at(0, 1), Caret::at(0, 3) }, {}, { 0 }, { Caret::at(0, 1), Caret::at(0, 3) } },
	{ "a caret inside the fold moves to the header", { Caret::at(0, 1), Caret::at(0, 4), Caret::at(1, 2) }, {}, { 0 }, { Caret::at(0, 1), Caret::at(0, 4) } },
};

TEST_CASE("[Stage][CodeEdit] toggling at the carets folds the lines the carets are on") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();

	for (const ToggleRow &row : TOGGLE_ROWS) {
		INFO("row: " << row.name);
		edit->set_text("test\n\tline1\ntest2\n\tline2");
		edit->remove_secondary_carets();
		for (int line : row.folded_before) {
			edit->fold_line(line);
		}
		put_carets(edit, row.carets);

		edit->toggle_foldable_lines_at_carets();
		CHECK(folded_lines(edit) == row.folded_after);
		expect_carets(edit, row.carets_after);
	}
}

struct TagRow {
	const char *name;
	Vector<DelimiterSpec> delimiters;
	const char *start_tag;
	const char *end_tag;
	String text;
	Lines starts;
	Lines ends;
};

void run_tag_row(CodeEdit *in_edit, const TagRow &in_row) {
	INFO("row: " << in_row.name);
	in_edit->set_code_region_tags(in_row.start_tag, in_row.end_tag);
	use_delimiters(in_edit, in_row.delimiters);
	in_edit->set_text(in_row.text);

	Lines starts;
	Lines ends;
	for (int i = 0; i < in_edit->get_line_count(); i++) {
		if (in_edit->is_line_code_region_start(i)) {
			starts.push_back(i);
		}
		if (in_edit->is_line_code_region_end(i)) {
			ends.push_back(i);
		}
	}
	CHECK(starts == in_row.starts);
	CHECK(ends == in_row.ends);
}

const TagRow TAG_ROWS[] = {
	{ "tags after a hash comment", { HASH_COMMENT }, "region", "endregion", "#region region_name\nline2\n#endregion", { 0 }, { 2 } },
	{ "tags after a slash comment", { SLASH_COMMENT }, "region", "endregion", "//region region_name\nline2\n//endregion", { 0 }, { 2 } },
	{ "tags need the delimiter of the editor", { HASH_COMMENT }, "region", "endregion", "//region a\nline2\n//endregion", {}, {} },
	{ "a block comment gives no tags", { BLOCK_COMMENT }, "region", "endregion", "/*region a\nline2\n/*endregion", {}, {} },
	{ "no delimiter gives no tags", {}, "region", "endregion", "#region a\nline2\n#endregion", {}, {} },
	{ "a tag must be the first word", { HASH_COMMENT }, "region", "endregion", "line #region a\nline #endregion", {}, {} },
	{ "an indented tag counts", { HASH_COMMENT }, "region", "endregion", "\t#region a\n\t#endregion", { 0 }, { 1 } },
	{ "a tag may stand alone", { HASH_COMMENT }, "region", "endregion", "#region\n#endregion", { 0 }, { 1 } },
	{ "a tag must be a whole word", { HASH_COMMENT }, "region", "endregion", "#regions a\n#endregions", {}, {} },
	{ "tags inside a string are ignored", { HASH_COMMENT, QUOTED_STRING }, "region", "endregion", "#region a\n\"\n#region b\n#endregion\n\"\n#endregion", { 0 }, { 5 } },
	{ "custom tags replace the default ones", { HASH_COMMENT }, "open", "close", "#region a\nline2\n#endregion\n#open a\nline5\n#close", { 3 }, { 5 } },
};

TEST_CASE("[Stage][CodeEdit] region tags are found by their comment and their words") {
	FoldingCodeEdit folding;
	for (const TagRow &row : TAG_ROWS) {
		run_tag_row(folding.get(), row);
	}
}

TEST_CASE("[Stage][CodeEdit] invalid region tags are refused") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();
	CHECK(edit->get_code_region_start_tag() == "region");
	CHECK(edit->get_code_region_end_tag() == "endregion");

	const struct {
		const char *name;
		const char *start;
		const char *end;
	} refused[] = {
		{ "identical tags", "same_tag", "same_tag" },
		{ "empty start tag", "", "endregion" },
		{ "empty end tag", "region", "" },
	};
	for (const auto &tags : refused) {
		INFO("tags: " << tags.name);
		MUTE_ERROR_PRINTING
		edit->set_code_region_tags(tags.start, tags.end);
		UNMUTE_ERROR_PRINTING
		CHECK(edit->get_code_region_start_tag() == "region");
		CHECK(edit->get_code_region_end_tag() == "endregion");
	}

	edit->set_code_region_tags("open", "close");
	CHECK(edit->get_code_region_start_tag() == "open");
	CHECK(edit->get_code_region_end_tag() == "close");
}

TEST_CASE("[Stage][CodeEdit] region tags follow the comment delimiters of the editor") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();
	const String text = "#region a\nline2\n#endregion\n//region b\nline5\n//endregion";

	// With two one line delimiters the shorter one gives the tags.
	use_delimiters(edit, { SLASH_COMMENT, HASH_COMMENT });
	edit->set_text(text);
	CHECK(foldable_lines(edit) == Lines{ 0 });
	CHECK(edit->is_line_code_region_start(0));
	CHECK_FALSE(edit->is_line_code_region_start(3));

	edit->remove_comment_delimiter("#");
	CHECK(foldable_lines(edit) == Lines{ 3 });
	CHECK_FALSE(edit->is_line_code_region_start(0));
	CHECK(edit->is_line_code_region_start(3));
	CHECK(edit->is_line_code_region_end(5));

	edit->clear_comment_delimiters();
	CHECK(foldable_lines(edit).is_empty());
	CHECK_FALSE(edit->is_line_code_region_start(3));
	CHECK_FALSE(edit->is_line_code_region_end(5));
}

const EditRow CREATE_REGION_ROWS[] = {
	{ "one selected line",
			"line1\nline2\nline3", { Caret::selecting(1, 0, 1, 4) },
			"line1\n#region New Code Region\nline2\n#endregion\nline3", { Caret::selecting(1, 8, 1, 23) } },
	{ "two selections on separate lines",
			"line1\nline2\nline3", { Caret::selecting(0, 0, 0, 4), Caret::selecting(2, 0, 2, 5) },
			"#region New Code Region\nline1\n#endregion\nline2\n#region New Code Region\nline3\n#endregion", { Caret::selecting(0, 8, 0, 23) } },
	{ "a selection and a plain caret",
			"line1\nline2\nline3", { Caret::selecting(0, 0, 0, 4), Caret::at(2, 5) },
			"#region New Code Region\nline1\n#endregion\nline2\nline3", { Caret::selecting(0, 8, 0, 23) } },
	{ "selections that share a line",
			"test line1\ntest line2\ntest line3", { Caret::selecting(0, 0, 1, 2), Caret::selecting(1, 4, 2, 5) },
			"#region New Code Region\ntest line1\ntest line2\ntest line3\n#endregion", { Caret::selecting(0, 8, 0, 23) } },
};

TEST_CASE("[Stage][CodeEdit] creating a code region wraps the selected lines in region tags") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();
	use_delimiters(edit, { HASH_COMMENT });
	run_undoable_rows(edit, CREATE_REGION_ROWS, [](CodeEdit *in_edit) { in_edit->create_code_region(); });
}

TEST_CASE("[Stage][CodeEdit] a new code region starts folded and selects its name") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();
	use_delimiters(edit, { HASH_COMMENT });
	edit->set_text("line1\nline2\nline3");
	put_carets(edit, { Caret::selecting(1, 0, 1, 4) });

	edit->create_code_region();
	CHECK(edit->is_line_code_region_start(1));
	CHECK(edit->is_line_code_region_end(3));
	CHECK(edit->get_selected_text() == "New Code Region");
	expect_fold(edit, 1, 3);

	edit->undo();
	expect_fold(edit, 0, 0);

	// Redoing puts the region back but does not fold it again.
	edit->redo();
	CHECK(edit->is_line_code_region_start(1));
	expect_fold(edit, 0, 0);
}

TEST_CASE("[Stage][CodeEdit] a code region needs a selection and a one line comment") {
	FoldingCodeEdit folding;
	CodeEdit *edit = folding.get();
	const String text = "line1\nline2\nline3";

	const struct {
		const char *name;
		Vector<DelimiterSpec> delimiters;
		Carets carets;
	} rows[] = {
		{ "no selection", { HASH_COMMENT }, { Caret::at(0, 2) } },
		{ "no comment delimiter", {}, { Caret::selecting(1, 0, 1, 4) } },
		{ "only a block comment", { BLOCK_COMMENT }, { Caret::selecting(1, 0, 1, 4) } },
	};
	for (const auto &row : rows) {
		INFO("row: " << row.name);
		use_delimiters(edit, row.delimiters);
		edit->set_text(text);
		put_carets(edit, row.carets);
		MUTE_ERROR_PRINTING
		edit->create_code_region();
		UNMUTE_ERROR_PRINTING
		expect_state(edit, text, row.carets);
	}
}

} // namespace TestCodeEditFolding

#endif // ADVANCED_GUI_DISABLED

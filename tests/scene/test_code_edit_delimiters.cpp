/**************************************************************************/
/*  test_code_edit_delimiters.cpp                                         */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_code_edit_delimiters)

#ifndef ADVANCED_GUI_DISABLED

#include "scene/ui/code_edit.h"
#include "tests/scene/code_edit_rows.h"
#include "tests/scene/text_edit_checks.h"

namespace TestCodeEditDelimiters {

using namespace CodeEditRows;

// String and comment delimiters have the same API under different names.
// Describing one kind as a table of member functions lets each test run for both.
struct DelimiterKind {
	const char *name;
	void (CodeEdit::*add_fn)(const String &, const String &, bool);
	void (CodeEdit::*remove_fn)(const String &);
	bool (CodeEdit::*has_fn)(const String &) const;
	void (CodeEdit::*set_fn)(const TypedArray<String> &);
	void (CodeEdit::*clear_fn)();
	TypedArray<String> (CodeEdit::*list_fn)() const;
	int (CodeEdit::*inside_fn)(int, int) const;

	void add(CodeEdit *in_edit, const String &in_start, const String &in_end) const { (in_edit->*add_fn)(in_start, in_end, false); }
	void remove(CodeEdit *in_edit, const String &in_start) const { (in_edit->*remove_fn)(in_start); }
	bool has(CodeEdit *in_edit, const String &in_start) const { return (in_edit->*has_fn)(in_start); }
	void set(CodeEdit *in_edit, const TypedArray<String> &in_values) const { (in_edit->*set_fn)(in_values); }
	void clear(CodeEdit *in_edit) const { (in_edit->*clear_fn)(); }
	int count(CodeEdit *in_edit) const { return (in_edit->*list_fn)().size(); }
	bool is_inside(CodeEdit *in_edit, int in_line, int in_column = -1) const { return (in_edit->*inside_fn)(in_line, in_column) != -1; }
	int find_index(CodeEdit *in_edit, int in_line, int in_column) const { return (in_edit->*inside_fn)(in_line, in_column); }
};

const DelimiterKind STRING_KIND = {
	"string",
	&CodeEdit::add_string_delimiter,
	&CodeEdit::remove_string_delimiter,
	&CodeEdit::has_string_delimiter,
	&CodeEdit::set_string_delimiters,
	&CodeEdit::clear_string_delimiters,
	&CodeEdit::get_string_delimiters,
	&CodeEdit::is_in_string,
};

const DelimiterKind COMMENT_KIND = {
	"comment",
	&CodeEdit::add_comment_delimiter,
	&CodeEdit::remove_comment_delimiter,
	&CodeEdit::has_comment_delimiter,
	&CodeEdit::set_comment_delimiters,
	&CodeEdit::clear_comment_delimiters,
	&CodeEdit::get_comment_delimiters,
	&CodeEdit::is_in_comment,
};

const DelimiterKind KINDS[] = { STRING_KIND, COMMENT_KIND };

// A new CodeEdit starts with default string and comment delimiters. The tests count
// delimiters, so they start from none.
class BareCodeEdit {
	StagedCodeEdit staged;

public:
	BareCodeEdit() {
		STRING_KIND.clear(staged.get());
		COMMENT_KIND.clear(staged.get());
	}

	CodeEdit *get() const { return staged.get(); }
};

// A delimiter of one kind that sits inside a delimiter of the other kind.
struct Nesting {
	const DelimiterKind &outer;
	const DelimiterKind &inner;
};

const Nesting NESTINGS[] = { { COMMENT_KIND, STRING_KIND }, { STRING_KIND, COMMENT_KIND } };

// What the span queries return for a position that is outside every delimiter.
const Point2 NOWHERE(-1, -1);

Point2 pos(int in_line, int in_column) {
	return Point2(in_column, in_line);
}

// One position and what the editor must report for it.
struct Probe {
	int line;
	int column;
	bool inside;
	Point2 start;
	Point2 end;
};

Probe outside(int in_line, int in_column) {
	return { in_line, in_column, false, NOWHERE, NOWHERE };
}

Probe within(int in_line, int in_column, const Point2 &in_start, const Point2 &in_end) {
	return { in_line, in_column, true, in_start, in_end };
}

void expect_probes(CodeEdit *in_edit, const DelimiterKind &in_kind, const Vector<Probe> &in_probes) {
	for (const Probe &probe : in_probes) {
		INFO("line " << probe.line << " column " << probe.column);
		CHECK(in_kind.is_inside(in_edit, probe.line, probe.column) == probe.inside);
		CHECK(in_edit->get_delimiter_start_position(probe.line, probe.column) == probe.start);
		CHECK(in_edit->get_delimiter_end_position(probe.line, probe.column) == probe.end);
	}
}

// Asking about a whole line is true when only delimiter text and blanks are on it.
void expect_whole_lines(CodeEdit *in_edit, const DelimiterKind &in_kind, int in_first_line, const Vector<bool> &in_inside) {
	for (int i = 0; i < in_inside.size(); i++) {
		INFO("line " << in_first_line + i);
		CHECK(in_kind.is_inside(in_edit, in_first_line + i) == in_inside[i]);
	}
}

void expect_keys(CodeEdit *in_edit, const DelimiterKind &in_kind, int in_line, int in_column, const String &in_start_key, const String &in_end_key) {
	const int index = in_kind.find_index(in_edit, in_line, in_column);
	CHECK(in_edit->get_delimiter_start_key(index) == in_start_key);
	CHECK(in_edit->get_delimiter_end_key(index) == in_end_key);
}

struct RejectedKeys {
	const char *start;
	const char *end;
	const char *absent_key;
};

TEST_CASE("[Stage][CodeEdit] delimiters can be added and removed") {
	for (const DelimiterKind &kind : KINDS) {
		INFO(kind.name);
		BareCodeEdit staged;
		CodeEdit *edit = staged.get();

		kind.add(edit, "\"", "\"");
		CHECK(kind.has(edit, "\""));
		CHECK(kind.count(edit) == 1);

		// The start key is taken. The duplicate scan stops early once the list holds two
		// keys of one length, so this row has to come while there is a single delimiter.
		MUTE_ERROR_PRINTING;
		kind.add(edit, "\"", "'");
		UNMUTE_ERROR_PRINTING;
		CHECK(kind.count(edit) == 1);

		// Two delimiters may close with the same key.
		kind.add(edit, "'", "\"");
		CHECK(kind.has(edit, "'"));
		CHECK(kind.count(edit) == 2);

		const RejectedKeys rejected[] = {
			{ "f", "\"", "f" }, // Keys must be symbols.
			{ "@", "f", "@" },
			{ "f", "f", "f" },
			{ "", "#", "#" }, // A start key is required.
		};
		MUTE_ERROR_PRINTING;
		for (const RejectedKeys &keys : rejected) {
			kind.add(edit, keys.start, keys.end);
			CHECK_FALSE(kind.has(edit, keys.absent_key));
			CHECK(kind.count(edit) == 2);
		}
		UNMUTE_ERROR_PRINTING;

		// An empty end key is allowed and means the delimiter ends with its line.
		kind.add(edit, "#", "");
		CHECK(kind.has(edit, "#"));
		CHECK(kind.count(edit) == 3);

		kind.remove(edit, "#");
		CHECK_FALSE(kind.has(edit, "#"));
		CHECK(kind.count(edit) == 2);

		// Setting replaces what was there. One entry holds the start and end key.
		kind.set(edit, TypedArray<String>({ "^^ ^^" }));
		CHECK_FALSE(kind.has(edit, "\""));
		CHECK(kind.has(edit, "^^"));
		CHECK(kind.count(edit) == 1);

		kind.clear(edit);
		CHECK_FALSE(kind.has(edit, "^^"));
		CHECK(kind.count(edit) == 0);
	}
}

TEST_CASE("[Stage][CodeEdit] a start key belongs to one kind of delimiter") {
	BareCodeEdit staged;
	CodeEdit *edit = staged.get();

	COMMENT_KIND.add(edit, "%", "");
	CHECK(COMMENT_KIND.count(edit) == 1);

	MUTE_ERROR_PRINTING;
	STRING_KIND.add(edit, "%", "");
	UNMUTE_ERROR_PRINTING;
	CHECK_FALSE(STRING_KIND.has(edit, "%"));
	CHECK(STRING_KIND.count(edit) == 0);

	STRING_KIND.add(edit, "'", "'");
	CHECK(STRING_KIND.has(edit, "'"));
	CHECK(COMMENT_KIND.count(edit) == 1);

	MUTE_ERROR_PRINTING;
	COMMENT_KIND.add(edit, "'", "");
	UNMUTE_ERROR_PRINTING;
	CHECK_FALSE(COMMENT_KIND.has(edit, "'"));
	CHECK(COMMENT_KIND.count(edit) == 1);

	// Removing a key through the other kind does nothing.
	COMMENT_KIND.remove(edit, "'");
	CHECK(STRING_KIND.has(edit, "'"));
	CHECK(STRING_KIND.count(edit) == 1);
	STRING_KIND.remove(edit, "%");
	CHECK(COMMENT_KIND.has(edit, "%"));
	CHECK(COMMENT_KIND.count(edit) == 1);

	// Clearing one kind leaves the other.
	COMMENT_KIND.clear(edit);
	CHECK(STRING_KIND.has(edit, "'"));
	CHECK(STRING_KIND.count(edit) == 1);

	COMMENT_KIND.add(edit, "%", "");
	STRING_KIND.clear(edit);
	CHECK(COMMENT_KIND.has(edit, "%"));
	CHECK(COMMENT_KIND.count(edit) == 1);
}

TEST_CASE("[Stage][CodeEdit] a delimiter without an end key stops at the end of the line") {
	for (const DelimiterKind &kind : KINDS) {
		INFO(kind.name);
		BareCodeEdit staged;
		CodeEdit *edit = staged.get();
		kind.add(edit, "#", "");
		CHECK(kind.count(edit) == 1);

		edit->set_text(" \n#\n ");
		expect_probes(edit, kind, {
										  outside(0, 1),
										  outside(1, 0),
										  within(1, 1, pos(1, 1), pos(1, 2)),
										  outside(2, 1),
								  });
		expect_keys(edit, kind, 1, 1, "#", "");
	}
}

TEST_CASE("[Stage][CodeEdit] a second start key on a line stays inside the first delimiter") {
	for (const DelimiterKind &kind : KINDS) {
		INFO(kind.name);
		BareCodeEdit staged;
		CodeEdit *edit = staged.get();
		kind.add(edit, "#", "");

		edit->set_text(" \n#  # \n ");
		const Point2 whole_run_end = pos(1, 6);
		expect_probes(edit, kind, {
										  outside(0, 1),
										  outside(1, 0),
										  within(1, 1, pos(1, 1), whole_run_end),
										  within(1, 5, pos(1, 1), whole_run_end),
										  outside(2, 1),
								  });
	}
}

TEST_CASE("[Stage][CodeEdit] a whole line is inside when only blanks come before the delimiter") {
	for (const DelimiterKind &kind : KINDS) {
		INFO(kind.name);
		BareCodeEdit staged;
		CodeEdit *edit = staged.get();
		kind.add(edit, "#", "");

		edit->set_text(" \n  #  # \n ");
		expect_whole_lines(edit, kind, 1, { true });

		edit->set_text(" \n  text #  # \n ");
		expect_whole_lines(edit, kind, 1, { false });
	}
}

TEST_CASE("[Stage][CodeEdit] removing, adding and clearing delimiters updates the lines") {
	for (const DelimiterKind &kind : KINDS) {
		INFO(kind.name);
		BareCodeEdit staged;
		CodeEdit *edit = staged.get();
		kind.add(edit, "#", "");
		edit->set_text(" \n  #  # \n ");

		kind.remove(edit, "#");
		CHECK_FALSE(kind.has(edit, "#"));
		CHECK(kind.count(edit) == 0);
		expect_whole_lines(edit, kind, 1, { false });

		kind.add(edit, "#", "");
		CHECK(kind.count(edit) == 1);
		expect_whole_lines(edit, kind, 1, { true });

		kind.clear(edit);
		CHECK(kind.count(edit) == 0);
		expect_whole_lines(edit, kind, 1, { false });
	}
}

TEST_CASE("[Stage][CodeEdit] a line only delimiter inside another kind of delimiter") {
	for (const Nesting &nesting : NESTINGS) {
		INFO(nesting.outer.name);
		BareCodeEdit staged;
		CodeEdit *edit = staged.get();
		nesting.outer.add(edit, "#", "");
		nesting.inner.add(edit, "&", "");
		CHECK(nesting.outer.count(edit) == 1);
		CHECK(nesting.inner.count(edit) == 1);

		edit->set_text(" \n#  & \n ");
		const Point2 line_end = pos(1, 6);
		expect_probes(edit, nesting.outer, {
												   outside(0, 1),
												   outside(1, 0),
												   within(1, 1, pos(1, 1), line_end),
												   within(1, 5, pos(1, 1), line_end),
												   outside(2, 1),
										   });
		CHECK_FALSE(nesting.inner.is_inside(edit, 1, 5));

		// Without the outer delimiter the inner one takes over its text.
		nesting.outer.remove(edit, "#");
		CHECK(nesting.outer.count(edit) == 0);
		expect_probes(edit, nesting.inner, {
												   outside(1, 1),
												   within(1, 5, pos(1, 4), line_end),
										   });
		CHECK_FALSE(nesting.outer.is_inside(edit, 1, 1));
	}
}

const char *const TWO_LINE_SPAN_TEXT = " \n # \n\n # \n ";
const char *const ONE_LINE_SPAN_TEXT = " \n #  # \n ";

TEST_CASE("[Stage][CodeEdit] a delimiter with an end key can close on its own line") {
	for (const DelimiterKind &kind : KINDS) {
		INFO(kind.name);
		BareCodeEdit staged;
		CodeEdit *edit = staged.get();
		kind.add(edit, "#", "#");
		CHECK(kind.count(edit) == 1);

		edit->set_text(ONE_LINE_SPAN_TEXT);
		expect_probes(edit, kind, {
										  outside(0, 1),
										  outside(1, 0),
										  within(1, 2, pos(1, 2), pos(1, 5)),
										  outside(1, 6),
										  outside(2, 1),
								  });
		expect_keys(edit, kind, 1, 2, "#", "#");
	}
}

TEST_CASE("[Stage][CodeEdit] a delimiter with an end key can span several lines") {
	const char *const texts[] = { TWO_LINE_SPAN_TEXT, " \n # \n \n # \n " };
	for (const DelimiterKind &kind : KINDS) {
		for (const char *text : texts) {
			INFO(kind.name);
			INFO(text);
			BareCodeEdit staged;
			CodeEdit *edit = staged.get();
			kind.add(edit, "#", "#");

			edit->set_text(text);
			const Point2 span_start = pos(1, 2);
			const Point2 span_end = pos(3, 2);
			expect_probes(edit, kind, {
											  outside(0, 1),
											  outside(1, 0),
											  within(1, 2, span_start, span_end),
											  within(2, 0, span_start, span_end),
											  within(3, 0, span_start, span_end),
											  outside(3, 3),
											  outside(4, 1),
									  });
			expect_keys(edit, kind, 1, 2, "#", "#");
		}
	}
}

TEST_CASE("[Stage][CodeEdit] delimiters of one kind do not nest") {
	for (const DelimiterKind &kind : KINDS) {
		INFO(kind.name);
		BareCodeEdit staged;
		CodeEdit *edit = staged.get();
		kind.add(edit, "#", "#");
		kind.add(edit, "^", "^");
		CHECK(kind.count(edit) == 2);

		edit->set_text(" \n # ^\n \n^ # \n ");
		const Point2 span_start = pos(1, 2);
		const Point2 span_end = pos(3, 3);
		expect_probes(edit, kind, {
										  outside(0, 1),
										  outside(1, 0),
										  within(1, 2, span_start, span_end),
										  within(2, 0, span_start, span_end),
										  within(3, 0, span_start, span_end),
										  outside(3, 3),
										  outside(4, 1),
								  });
		expect_keys(edit, kind, 1, 2, "#", "#");
	}
}

TEST_CASE("[Stage][CodeEdit] a delimiter that never closes runs to the end of the text") {
	for (const DelimiterKind &kind : KINDS) {
		INFO(kind.name);
		BareCodeEdit staged;
		CodeEdit *edit = staged.get();
		kind.add(edit, "#", "#");

		edit->set_text(" \n # \n ");
		expect_probes(edit, kind, { within(1, 2, pos(1, 2), NOWHERE) });
		expect_keys(edit, kind, 1, 2, "#", "#");
	}
}

TEST_CASE("[Stage][CodeEdit] whole line queries for delimiters that span lines") {
	for (const DelimiterKind &kind : KINDS) {
		INFO(kind.name);
		BareCodeEdit staged;
		CodeEdit *edit = staged.get();
		kind.add(edit, "#", "#");

		edit->set_text(" \n # \n\n #\n ");
		expect_whole_lines(edit, kind, 1, { true, true, true });

		edit->set_text(" \n test # \n\n # test \n ");
		expect_whole_lines(edit, kind, 1, { false, true, false });
	}
}

TEST_CASE("[Stage][CodeEdit] typing a delimiter key updates the lines after it") {
	for (const DelimiterKind &kind : KINDS) {
		INFO(kind.name);
		BareCodeEdit staged;
		CodeEdit *edit = staged.get();
		kind.add(edit, "#", "#");

		edit->set_text("\n\n");
		place_caret(edit, 0, 0);
		expect_whole_lines(edit, kind, 0, { false, false });

		edit->insert_text_at_caret("#");
		expect_whole_lines(edit, kind, 0, { true, true });

		// The second key closes the delimiter again.
		edit->insert_text_at_caret("#");
		expect_whole_lines(edit, kind, 0, { true, false });
	}
}

TEST_CASE("[Stage][CodeEdit] a multi line delimiter of the other kind inside one delimiter") {
	for (const Nesting &nesting : NESTINGS) {
		INFO(nesting.outer.name);
		BareCodeEdit staged;
		CodeEdit *edit = staged.get();
		nesting.outer.add(edit, "#", "#");
		nesting.inner.add(edit, "^", "^");
		CHECK(nesting.outer.count(edit) == 1);
		CHECK(nesting.inner.count(edit) == 1);

		edit->set_text(" \n # ^\n \n^ # \n ");
		const Point2 span_start = pos(1, 2);
		const Point2 span_end = pos(3, 3);
		expect_probes(edit, nesting.outer, {
												   outside(0, 1),
												   outside(1, 0),
												   within(1, 2, span_start, span_end),
												   within(2, 0, span_start, span_end),
												   within(3, 0, span_start, span_end),
												   outside(3, 3),
												   outside(4, 1),
										   });
		expect_keys(edit, nesting.outer, 1, 2, "#", "#");

		// The inner key must not split the outer delimiter into separate lines.
		expect_whole_lines(edit, nesting.outer, 1, { true, true, true });
	}
}

} // namespace TestCodeEditDelimiters

#endif // ADVANCED_GUI_DISABLED

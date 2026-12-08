/**************************************************************************/
/*  test_indent_guides.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_indent_guides)

#ifdef TOOLS_ENABLED

#include "editor/widgets/indent_guides.h"

namespace TestIndentGuides {

TEST_CASE("[Editor][IndentGuides] Depth is the indent divided by the unit") {
	const Vector<int> depths = IndentGuides::get_depths({ 0, 4, 8, 6, 0 }, 4);
	CHECK(depths == Vector<int>{ 0, 1, 2, 1, 0 });
}

TEST_CASE("[Editor][IndentGuides] A blank line takes the smaller depth around it") {
	CHECK(IndentGuides::get_depths({ 4, -1, 8 }, 4) == Vector<int>{ 1, 1, 2 });
	CHECK(IndentGuides::get_depths({ 8, -1, -1, 4 }, 4) == Vector<int>{ 2, 1, 1, 1 });
	CHECK(IndentGuides::get_depths({ 4, -1, 0 }, 4) == Vector<int>{ 1, 0, 0 });
}

TEST_CASE("[Editor][IndentGuides] A blank line with no code on one side has depth zero") {
	CHECK(IndentGuides::get_depths({ -1, 4 }, 4) == Vector<int>{ 0, 1 });
	CHECK(IndentGuides::get_depths({ 4, -1 }, 4) == Vector<int>{ 1, 0 });
	CHECK(IndentGuides::get_depths({ -1 }, 4).size() == 1);
}

TEST_CASE("[Editor][IndentGuides] An indent unit below one gives no depths") {
	MUTE_ERROR_PRINTING
	CHECK(IndentGuides::get_depths({ 4 }, 0).is_empty());
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[Editor][IndentGuides] The active span is the run of lines at least as deep as the caret line") {
	const Vector<int> depths = { 0, 1, 2, 2, 1, 1, 0, 1 };
	IndentGuides::Span span = IndentGuides::get_active_span(depths, 2);
	CHECK(span.level == 1);
	CHECK(span.first == 2);
	CHECK(span.last == 3);

	span = IndentGuides::get_active_span(depths, 4);
	CHECK(span.level == 0);
	CHECK(span.first == 1);
	CHECK(span.last == 5);
}

TEST_CASE("[Editor][IndentGuides] A line at depth zero or out of range has no active span") {
	const Vector<int> depths = { 0, 1 };
	CHECK(IndentGuides::get_active_span(depths, 0).level == -1);
	CHECK(IndentGuides::get_active_span(depths, -1).level == -1);
	CHECK(IndentGuides::get_active_span(depths, 2).level == -1);
}

} // namespace TestIndentGuides

#endif // TOOLS_ENABLED

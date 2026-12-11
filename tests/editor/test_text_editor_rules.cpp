/**************************************************************************/
/*  test_text_editor_rules.cpp                                            */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_text_editor_rules)

#ifdef TOOLS_ENABLED

#include "editor/script/text_editor_rules.h"
#include "scene/ui/code_edit.h"

namespace TestTextEditorRules {

TEST_CASE("[Editor][TextEditorRules] A menu row shows a trimmed line of at most 50 characters") {
	CHECK(TextEditorRules::menu_line_preview("\tif a:\tpass  ") == "if a:  pass");
	CHECK(TextEditorRules::menu_line_preview(String("x").repeat(60)).length() == 50);
	CHECK(TextEditorRules::menu_line_preview("\t \t") == "");
}

TEST_CASE("[Editor][TextEditorRules] A range holds both of its ends") {
	const TextEditorRules::TextRange range = { 2, 4, 5, 1 };
	CHECK(TextEditorRules::range_holds(range, 2, 4));
	CHECK(TextEditorRules::range_holds(range, 5, 1));
	CHECK(TextEditorRules::range_holds(range, 3, 0));
	CHECK_FALSE(TextEditorRules::range_holds(range, 2, 3));
	CHECK_FALSE(TextEditorRules::range_holds(range, 5, 2));
	CHECK_FALSE(TextEditorRules::range_holds(range, 1, 9));
	CHECK_FALSE(TextEditorRules::range_holds(range, 6, 0));
}

TEST_CASE("[Editor][TextEditorRules] Stepping through breakpoints wraps around") {
	const Vector<int32_t> lines = { 3, 7, 12 };
	CHECK(TextEditorRules::breakpoint_after(lines, 0) == 3);
	CHECK(TextEditorRules::breakpoint_after(lines, 7) == 12);
	CHECK(TextEditorRules::breakpoint_after(lines, 12) == 3);
	CHECK(TextEditorRules::breakpoint_before(lines, 20) == 12);
	CHECK(TextEditorRules::breakpoint_before(lines, 7) == 3);
	CHECK(TextEditorRules::breakpoint_before(lines, 3) == 12);
}

TEST_CASE("[Stage][Editor][TextEditorRules] Toggling sets a breakpoint and clears a selection that has one") {
	CodeEdit *text = heap_new(CodeEdit);
	text->set_text("a\nb\nc\nd");
	text->set_draw_breakpoints_gutter(true);

	text->set_caret_line(1);
	TextEditorRules::toggle_breakpoints_at_carets(text);
	CHECK(text->get_breakpointed_lines() == PackedInt32Array({ 1 }));

	text->set_line_as_breakpoint(3, true);
	text->select(0, 0, 3, 1);
	TextEditorRules::toggle_breakpoints_at_carets(text);
	CHECK(text->get_breakpointed_lines().is_empty());

	heap_delete(text);
}

} // namespace TestTextEditorRules

#endif // TOOLS_ENABLED

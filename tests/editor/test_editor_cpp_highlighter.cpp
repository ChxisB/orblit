/**************************************************************************/
/*  test_editor_cpp_highlighter.cpp                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_cpp_highlighter)

#ifdef TOOLS_ENABLED

#include "editor/script/syntax_highlighters.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/text_edit.h"

namespace TestEditorCppHighlighter {

static Color color_at(const Dictionary &p_line, int p_column) {
	REQUIRE(p_line.has(p_column));
	return Dictionary(p_line[p_column])["color"];
}

TEST_CASE("[Stage][Editor] The C++ highlighter colors a directive, a keyword and a comment") {
	const Color keyword = EDITOR_GET("text_editor/theme/highlighting/keyword_color");
	const Color directive = EDITOR_GET("text_editor/theme/highlighting/control_flow_keyword_color");
	const Color comment = EDITOR_GET("text_editor/theme/highlighting/comment_color");

	TextEdit *edit = memnew(TextEdit);
	Ref<EditorCppSyntaxHighlighter> highlighter;
	highlighter.instantiate();
	edit->set_text("#include \"a.h\"\nstatic int x; // note");
	edit->set_syntax_highlighter(highlighter);
	highlighter->update_cache();

	CHECK(color_at(highlighter->get_line_syntax_highlighting(0), 0) == directive);
	const Dictionary code_line = highlighter->get_line_syntax_highlighting(1);
	CHECK(color_at(code_line, 0) == keyword);
	CHECK(color_at(code_line, 14) == comment);

	const PackedStringArray languages = highlighter->_get_supported_languages();
	CHECK(languages.has("cpp"));
	CHECK(languages.has("h"));

	memdelete(edit);
}

} // namespace TestEditorCppHighlighter

#endif // TOOLS_ENABLED

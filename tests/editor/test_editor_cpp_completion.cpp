/**************************************************************************/
/*  test_editor_cpp_completion.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_cpp_completion)

#ifdef TOOLS_ENABLED

#include "editor/script/text_editor.h"

namespace TestEditorCppCompletion {

static String at_caret(const String &in_before, const String &in_after = String()) {
	return in_before + String::chr(0xFFFF) + in_after;
}

static bool offers(const List<EditorLanguage::CompletionOption> &in_options, const String &in_text, EditorLanguage::CompletionKind in_kind) {
	for (const EditorLanguage::CompletionOption &option : in_options) {
		if (option.insert_text == in_text && option.kind == in_kind) {
			return true;
		}
	}
	return false;
}

TEST_CASE("[Stage][Editor] C++ completion offers keywords and words from the file") {
	List<EditorLanguage::CompletionOption> options;
	TextEditor::collect_cpp_completions(at_caret("int speed_limit = 3;\nvoid go() { spe"), &options);

	CHECK(offers(options, "return", EditorLanguage::CompletionKind::KEYWORD));
	CHECK(offers(options, "speed_limit", EditorLanguage::CompletionKind::PLAIN_TEXT));
}

TEST_CASE("[Stage][Editor] C++ completion leaves out the word being typed and short words") {
	List<EditorLanguage::CompletionOption> options;
	TextEditor::collect_cpp_completions(at_caret("int go = 1;\nspe", "ed_now = 2;"), &options);

	CHECK_FALSE(offers(options, "speed_now", EditorLanguage::CompletionKind::PLAIN_TEXT));
	CHECK_FALSE(offers(options, "go", EditorLanguage::CompletionKind::PLAIN_TEXT));
	CHECK_FALSE(offers(options, "spe", EditorLanguage::CompletionKind::PLAIN_TEXT));
}

TEST_CASE("[Stage][Editor] C++ completion offers a keyword once and skips numbers") {
	List<EditorLanguage::CompletionOption> options;
	TextEditor::collect_cpp_completions(at_caret("static int count = 100;\nstatic int total = 0x10;\nst"), &options);

	int static_offers = 0;
	for (const EditorLanguage::CompletionOption &option : options) {
		static_offers += option.insert_text == "static" ? 1 : 0;
	}
	CHECK(static_offers == 1);
	CHECK_FALSE(offers(options, "100", EditorLanguage::CompletionKind::PLAIN_TEXT));
	CHECK_FALSE(offers(options, "0x10", EditorLanguage::CompletionKind::PLAIN_TEXT));
	CHECK(offers(options, "total", EditorLanguage::CompletionKind::PLAIN_TEXT));
}

TEST_CASE("[Stage][Editor] C++ completion stays quiet without a word to finish") {
	List<EditorLanguage::CompletionOption> options;
	TextEditor::collect_cpp_completions(at_caret("int speed = 1; "), &options);
	TextEditor::collect_cpp_completions(at_caret("player."), &options);
	TextEditor::collect_cpp_completions("no sentinel here", &options);
	CHECK(options.is_empty());
}

} // namespace TestEditorCppCompletion

#endif // TOOLS_ENABLED

/**************************************************************************/
/*  text_editor.cpp                                                       */

#include "text_editor.h"

#include "core/containers/hash_set.h"
#include "core/io/json.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/script/syntax_highlighters.h"
#include "editor/settings/editor_settings.h"

namespace {

// Words shorter than this are rarely worth a suggestion, and typing them is as fast.
constexpr int cpp_completion_min_word_length = 3;

// The 0xFFFF caret sentinel counts as part of a word, so the word under the caret stays whole
// and is not offered back to the user.
bool is_cpp_word_char(char32_t p_char) {
	return is_ascii_identifier_char(p_char) || p_char == 0xFFFF;
}

HashSet<String> find_cpp_words(const String &p_code, int p_caret) {
	HashSet<String> words;
	const int length = p_code.length();
	int i = 0;
	while (i < length) {
		if (!is_cpp_word_char(p_code[i])) {
			i++;
			continue;
		}
		const int start = i;
		while (i < length && is_cpp_word_char(p_code[i])) {
			i++;
		}
		const bool has_caret = start <= p_caret && p_caret < i;
		if (!has_caret && i - start >= cpp_completion_min_word_length && !is_digit(p_code[start])) {
			words.insert(p_code.substr(start, i - start));
		}
	}
	return words;
}

} // namespace

void TextEditor::collect_cpp_completions(const String &p_code, List<EditorLanguage::CompletionOption> *r_options) {
	const int caret = p_code.find_char(0xFFFF);
	if (caret < 0) {
		return;
	}
	int prefix_start = caret;
	while (prefix_start > 0 && is_ascii_identifier_char(p_code[prefix_start - 1])) {
		prefix_start--;
	}
	// A suggestion needs a first letter, so nothing pops up after a space or a symbol.
	if (prefix_start == caret) {
		return;
	}

	const PackedStringArray keywords = EditorCppSyntaxHighlighter::get_keywords();
	for (const String &keyword : keywords) {
		r_options->push_back(EditorLanguage::CompletionOption(keyword, EditorLanguage::CompletionKind::KEYWORD, EditorLanguage::CompletionLocation::OTHER));
	}
	// shortcut: the file is scanned on each request, fine below about 1 MB, index it past that.
	for (const String &word : find_cpp_words(p_code, caret)) {
		if (!keywords.has(word)) {
			r_options->push_back(EditorLanguage::CompletionOption(word, EditorLanguage::CompletionKind::PLAIN_TEXT, EditorLanguage::CompletionLocation::LOCAL));
		}
	}
}

void TextEditor::_code_complete_text(void *p_ud, const String &p_code, List<EditorLanguage::CompletionOption> *r_options, bool &) {
	const TextEditor *editor = static_cast<const TextEditor *>(p_ud);
	// The C++ highlighter marks a file as C or C++, so completion follows the same choice.
	if (Object::cast_to<EditorCppSyntaxHighlighter>(editor->code_editor->get_text_editor()->get_syntax_highlighter().ptr())) {
		collect_cpp_completions(p_code, r_options);
	}
}

void TextEditor::_validate_script() {
	TextEditorBase::_validate_script();

	Ref<JSON> json_file = edited_res;
	if (json_file.is_valid()) {
		CodeEdit *te = code_editor->get_text_editor();

		te->set_line_background_color(code_editor->get_error_pos().x, Color(0, 0, 0, 0));
		code_editor->set_error("");

		if (json_file->parse(te->get_text(), true) != OK) {
			code_editor->set_error(json_file->get_error_message().replace("[", "[lb]"));
			code_editor->set_error_pos(json_file->get_error_line(), 0);
			te->set_line_background_color(code_editor->get_error_pos().x, EDITOR_GET("text_editor/theme/highlighting/mark_color"));
		}
	}
}

void TextEditor::apply_code() {
	Ref<TextFile> text_file = edited_res;
	if (text_file.is_valid()) {
		text_file->set_text(code_editor->get_text_editor()->get_text());
	}

	Ref<JSON> json_file = edited_res;
	if (json_file.is_valid()) {
		json_file->parse(code_editor->get_text_editor()->get_text(), true);
	}
	code_editor->get_text_editor()->get_syntax_highlighter()->update_cache();
}

ScriptEditorBase *TextEditor::create_editor(const Ref<Resource> &p_resource) {
	if (Object::cast_to<TextFile>(*p_resource) || Object::cast_to<JSON>(*p_resource)) {
		return memnew(TextEditor);
	}
	return nullptr;
}

void TextEditor::register_editor() {
	ScriptEditor::register_create_script_editor_function(create_editor);
}

TextEditor::TextEditor() {
	code_editor->set_code_complete_func(_code_complete_text, this);
	code_editor->get_text_editor()->set_code_completion_enabled(true);
	add_child(code_editor);
}

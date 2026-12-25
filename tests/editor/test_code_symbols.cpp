/**************************************************************************/
/*  test_code_symbols.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_code_symbols)

#ifdef TOOLS_ENABLED

#include "editor/settings/editor_settings.h"
#include "editor/widgets/code_editor.h"
#include "editor/widgets/code_symbols.h"
#include "scene/ui/button.h"
#include "scene/ui/code_edit.h"

namespace TestCodeSymbols {

static String names_of(const Vector<CodeSymbol> &in_symbols) {
	Vector<String> names;
	for (const CodeSymbol &symbol : in_symbols) {
		names.push_back(symbol.name);
	}
	return String(",").join(names);
}

TEST_CASE("[Editor][CodeSymbols] A function has its name, first line and closing line") {
	const Vector<CodeSymbol> symbols = CodeSymbols::scan("int a;\nvoid foo(int x) {\n\treturn;\n}\n");
	REQUIRE(symbols.size() == 1);
	CHECK(symbols[0].name == "foo");
	CHECK(symbols[0].line == 1);
	CHECK(symbols[0].end_line == 3);
	CHECK(symbols[0].parent == -1);
}

TEST_CASE("[Editor][CodeSymbols] A method nests in its class") {
	const Vector<CodeSymbol> symbols = CodeSymbols::scan("class Foo {\npublic:\n\tvoid bar() {\n\t}\n};\n");
	REQUIRE(symbols.size() == 2);
	CHECK(names_of(symbols) == "Foo,bar");
	CHECK(symbols[1].parent == 0);
	CHECK(symbols[1].line == 2);
}

TEST_CASE("[Editor][CodeSymbols] Control flow and lambdas are not symbols") {
	const String code = "void run() {\n\tif (a) {\n\t}\n\tfor (int i = 0; i < n; i++) {\n\t}\n\twhile (b) {\n\t}\n\tauto f = [&](int x) {\n\t};\n\ttry {\n\t} catch (...) {\n\t}\n\tif (a) {\n\t} else {\n\t}\n}\n";
	CHECK(names_of(CodeSymbols::scan(code)) == "run");
}

TEST_CASE("[Editor][CodeSymbols] Braces in comments, strings and directives are ignored") {
	const String code = "// void a() {\n/* void b() { */\nconst char *s = \"{\";\nchar c = '{';\n#define X {\nvoid real() {\n}\n";
	const Vector<CodeSymbol> symbols = CodeSymbols::scan(code);
	REQUIRE(symbols.size() == 1);
	CHECK(symbols[0].name == "real");
	CHECK(symbols[0].line == 5);
	CHECK(symbols[0].end_line == 6);
}

TEST_CASE("[Editor][CodeSymbols] A directive that continues past a backslash is skipped whole") {
	const Vector<CodeSymbol> symbols = CodeSymbols::scan("#define X \\\n\t{ \\\n\t}\nvoid f() {\n}\n");
	REQUIRE(symbols.size() == 1);
	CHECK(symbols[0].line == 3);
}

TEST_CASE("[Editor][CodeSymbols] Types are named past templates, bases and export macros") {
	CHECK(names_of(CodeSymbols::scan("template <class T>\nstruct Box : public Base<T> {\n};\n")) == "Box");
	CHECK(names_of(CodeSymbols::scan("class API_EXPORT Widget final : Base {\n};\n")) == "Widget");
	CHECK(names_of(CodeSymbols::scan("enum class Mode : int {\n\tA,\n};\n")) == "Mode");
	CHECK(names_of(CodeSymbols::scan("namespace A::B {\n}\n")) == "A::B");
}

TEST_CASE("[Editor][CodeSymbols] An unnamed namespace is not a symbol but its functions are") {
	const Vector<CodeSymbol> symbols = CodeSymbols::scan("namespace {\nvoid helper() {\n}\n}\n");
	REQUIRE(symbols.size() == 1);
	CHECK(symbols[0].name == "helper");
	CHECK(symbols[0].parent == -1);
}

TEST_CASE("[Editor][CodeSymbols] A qualified function and a header on later lines keep their name and line") {
	const Vector<CodeSymbol> symbols = CodeSymbols::scan("int x;\n\nvoid Foo::bar(\n\t\tint a)\n\t\tconst\n{\n}\n");
	REQUIRE(symbols.size() == 1);
	CHECK(symbols[0].name == "Foo::bar");
	CHECK(symbols[0].line == 2);
	CHECK(symbols[0].end_line == 6);
}

TEST_CASE("[Editor][CodeSymbols] A block that never closes ends on the last line") {
	const Vector<CodeSymbol> symbols = CodeSymbols::scan("void f() {\n\tint a;\n");
	REQUIRE(symbols.size() == 1);
	CHECK(symbols[0].end_line == 2);
}

TEST_CASE("[Editor][CodeSymbols] A stray closing brace is ignored") {
	CHECK(names_of(CodeSymbols::scan("}\nvoid f() {\n}\n")) == "f");
}

TEST_CASE("[Editor][CodeSymbols] The chain at a line runs from the outermost symbol to the innermost") {
	const Vector<CodeSymbol> symbols = CodeSymbols::scan("class A {\n\tvoid f() {\n\t\tint x;\n\t}\n\tvoid g() {\n\t}\n};\nvoid h() {\n}\n");
	CHECK(CodeSymbols::get_chain(symbols, 2) == Vector<int>{ 0, 1 });
	CHECK(CodeSymbols::get_chain(symbols, 4) == Vector<int>{ 0, 2 });
	CHECK(CodeSymbols::get_chain(symbols, 7) == Vector<int>{ 3 });
	CHECK(CodeSymbols::get_chain(symbols, 6).size() == 1);
	CHECK(CodeSymbols::get_chain(symbols, 10).is_empty());
}

TEST_CASE("[Editor][CodeSymbols] A shader function is a symbol") {
	CHECK(names_of(CodeSymbols::scan("shader_type spatial;\nuniform float k = 1.0;\nvoid fragment() {\n\tALBEDO = vec3(k);\n}\n")) == "fragment");
}

TEST_CASE("[Editor][CodeSymbols] The editor shows the symbols around the caret as crumbs") {
	// The Script editor registers the shortcuts this widget reads, and a test has none.
	MUTE_ERROR_PRINTING
	CodeTextEditor *editor = heap_new(CodeTextEditor);
	UNMUTE_ERROR_PRINTING
	// Out of the stage, the editor scans at once instead of waiting for its timer.
	editor->get_text_editor()->set_text("class A { void f() {\n}\n};\n");

	Vector<String> crumbs;
	const TypedArray<Entity> buttons = editor->find_children("*", "Button", true, false);
	for (int i = 0; i < buttons.size(); i++) {
		const Button *button = Object::cast_to<Button>(buttons[i]);
		if (button->get_text() == "A" || button->get_text() == "f") {
			crumbs.push_back(button->get_text());
		}
	}
	CHECK(String(",").join(crumbs) == "A,f");
	heap_delete(editor);
}

TEST_CASE("[Editor][CodeTextEditor] A narrow column wraps long lines and keeps the minimap off when settings apply") {
	// The Script editor registers the shortcuts this widget reads, and a test has none.
	MUTE_ERROR_PRINTING
	CodeTextEditor *editor = heap_new(CodeTextEditor);
	UNMUTE_ERROR_PRINTING
	EditorSettings::get_singleton()->set_manually("text_editor/appearance/minimap/show_minimap", true);
	editor->update_editor_settings();
	REQUIRE(editor->get_text_editor()->is_drawing_minimap());

	editor->fit_narrow_column();
	editor->update_editor_settings();

	CHECK_FALSE(editor->get_text_editor()->is_drawing_minimap());
	CHECK(editor->get_text_editor()->get_line_wrapping_mode() == TextEdit::LINE_WRAPPING_BOUNDARY);
	heap_delete(editor);
}

} // namespace TestCodeSymbols

#endif // TOOLS_ENABLED

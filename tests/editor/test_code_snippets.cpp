/**************************************************************************/
/*  test_code_snippets.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_code_snippets)

#ifdef TOOLS_ENABLED

#include "core/config/project_settings.h"
#include "core/input/input_event.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "editor/widgets/code_snippet_tool.h"
#include "editor/widgets/code_snippets.h"
#include "scene/stage/stage.h"
#include "scene/ui/code_edit.h"
#include "tests/test_utils.h"

namespace TestCodeSnippets {

static CodeSnippet make_snippet(const String &in_name_arg, const String &in_body, const String &in_group_arg = "") {
	return { in_name_arg, in_group_arg, "", in_body };
}

static CodeSnippetResult expand(const String &in_body, const Vector<String> &in_args = Vector<String>(), const String &in_selection = "") {
	return CodeSnippets::expand(make_snippet("a", in_body), { in_args, in_selection, "\t", "  " });
}

TEST_CASE("[Editor][CodeSnippets] Words fill the placeholders in the order the names first appear") {
	const CodeSnippetResult result = expand("{type=float} {name=x} = {value=0.0};", { "int", "count" });
	CHECK(result.text == "int count = 0.0;");
	REQUIRE(result.holes.size() == 1);
	CHECK(result.holes[0].start == 12);
	CHECK(result.holes[0].length == 3);
}

TEST_CASE("[Editor][CodeSnippets] A placeholder with no word is a hole that holds its default") {
	const CodeSnippetResult result = expand("f({a=1}, {b=22}, {c})");
	CHECK(result.text == "f(1, 22, )");
	REQUIRE(result.holes.size() == 3);
	CHECK(result.holes[1].start == 5);
	CHECK(result.holes[1].length == 2);
	CHECK(result.holes[2].start == 9);
	CHECK(result.holes[2].length == 0);
}

TEST_CASE("[Editor][CodeSnippets] A name that appears twice is one hole and shares its default") {
	const CodeSnippetResult result = expand("{i=n} < {i}");
	CHECK(result.text == "n < n");
	CHECK(result.holes.size() == 1);
	CHECK(expand("{i=n} < {i}", { "k" }).text == "k < k");
	CHECK(expand("{i=n} < {i}", { "k" }).holes.is_empty());
}

TEST_CASE("[Editor][CodeSnippets] The selection fills its place and the marker sets the end") {
	const CodeSnippetResult result = expand("if (x) {\n\t{selection}|CURSOR|\n}", Vector<String>(), "work();");
	CHECK(result.text == "if (x) {\n\t  work();\n\t}");
	CHECK(result.end == String("if (x) {\n\t  work();").length());
	CHECK(result.holes.is_empty());
	CHECK(expand("ab").end == 2);
}

TEST_CASE("[Editor][CodeSnippets] Lines after the first take the indent and each leading tab becomes the unit") {
	const CodeSnippetResult result = CodeSnippets::expand(make_snippet("a", "\tx\n\t\ty"), { {}, "", "  ", "    " });
	CHECK(result.text == "    x\n" + String(" ").repeat(10) + "y");
}

TEST_CASE("[Editor][CodeSnippets] A doubled brace is a plain brace and other braces stay") {
	CHECK(expand("{{name} {\n} {a b} {").text == "{name} {\n\t} {a b} {");
	CHECK(expand("x{y=1").text == "x{y=1");
}

TEST_CASE("[Editor][CodeSnippets] Dedent drops the base indent and writes the rest as tabs") {
	CHECK(CodeSnippets::dedent("a\n\t\tb\n\t\t\tc", "\t\t", "\t") == "a\nb\n\tc");
	CHECK(CodeSnippets::dedent("\t\ta\n\t\t    b\n", "\t\t", "    ") == "a\n\tb\n");
	CHECK(CodeSnippets::dedent("a\n  b", "", "  ") == "a\n\tb");
}

TEST_CASE("[Editor][CodeSnippets] The position of a character counts lines and columns") {
	CHECK(CodeSnippets::get_position("ab\ncd", 4) == Point2i(1, 1));
	CHECK(CodeSnippets::get_position("ab\ncd", 2) == Point2i(2, 0));
	CHECK(CodeSnippets::get_position("ab", 9) == Point2i(2, 0));
}

TEST_CASE("[Editor][CodeSnippets] Every built-in has a one word name and expands with holes inside its text") {
	HashSet<String> names;
	for (const CodeSnippet &snippet : CodeSnippets::get_built_in()) {
		CHECK(CodeSnippets::is_valid_name(snippet.name));
		CHECK(!names.has(snippet.name));
		names.insert(snippet.name);
		const CodeSnippetResult result = CodeSnippets::expand(snippet, { {}, "", "", "\t" });
		CHECK_MESSAGE(!result.text.contains("|CURSOR|"), snippet.name);
		CHECK_MESSAGE(!result.text.contains("{selection}"), snippet.name);
		CHECK_MESSAGE(result.end <= result.text.length(), snippet.name);
		for (const CodeSnippetHole &hole : result.holes) {
			CHECK_MESSAGE(hole.start + hole.length <= result.text.length(), snippet.name);
		}
	}
}

TEST_CASE("[Editor][CodeSnippets] A group lists its own snippets and those of every group") {
	const Vector<CodeSnippet> shader = CodeSnippets::get_for_group("shader", "");
	const Vector<CodeSnippet> other = CodeSnippets::get_for_group("text", "");
	bool has_canvas = false;
	for (const CodeSnippet &snippet : shader) {
		has_canvas = has_canvas || snippet.name == "canvas";
	}
	CHECK(has_canvas);
	CHECK(other.size() < shader.size());
	CHECK(!other.is_empty());
	for (const CodeSnippet &snippet : other) {
		CHECK(snippet.group.is_empty());
	}
}

TEST_CASE("[Editor][CodeSnippets] The project file adds a snippet and a snippet of the same name hides the built-in") {
	const String file = R"({
		"mine": { "body": ["a", "b"], "description": "Two lines" },
		"canvas": { "group": "shader", "body": "mine" },
		"other": { "group": "text", "body": "x" }
	})";
	const Vector<CodeSnippet> found = CodeSnippets::get_for_group("shader", file);
	int canvas_count = 0;
	String canvas_body;
	String mine_body;
	for (const CodeSnippet &snippet : found) {
		if (snippet.name == "canvas") {
			canvas_count++;
			canvas_body = snippet.body;
		}
		if (snippet.name == "mine") {
			mine_body = snippet.body;
		}
		CHECK(snippet.name != "other");
	}
	CHECK(canvas_count == 1);
	CHECK(canvas_body == "mine");
	CHECK(mine_body == "a\nb");
}

TEST_CASE("[Editor][CodeSnippets] A bad entry or a bad file leaves the built-ins") {
	MUTE_ERROR_PRINTING;
	const Vector<CodeSnippet> some_bad = CodeSnippets::read_file(R"({ "ok": { "body": "x" }, "two words": { "body": "x" }, "nobody": {}, "list": [] })");
	REQUIRE(some_bad.size() == 1);
	CHECK(some_bad[0].name == "ok");
	CHECK(CodeSnippets::read_file("not json").is_empty());
	CHECK(CodeSnippets::get_for_group("shader", "[1]").size() == CodeSnippets::get_for_group("shader", "").size());
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Editor][CodeSnippets] A snippet added to a file reads back and an unreadable file is refused") {
	const CodeSnippet snippet = { "wrap", "shader", "Wraps it", "a\n\tb" };
	const String text = CodeSnippets::add_to_file("", snippet);
	const Vector<CodeSnippet> read = CodeSnippets::read_file(text);
	REQUIRE(read.size() == 1);
	CHECK(read[0].body == "a\n\tb");
	CHECK(read[0].group == "shader");
	CHECK(read[0].description == "Wraps it");
	CHECK(CodeSnippets::read_file(CodeSnippets::add_to_file(text, make_snippet("more", "z"))).size() == 2);
	MUTE_ERROR_PRINTING;
	CHECK(CodeSnippets::add_to_file("not json", snippet).is_empty());
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Editor][CodeSnippets] A name is one word") {
	CHECK(CodeSnippets::is_valid_name("for"));
	CHECK_FALSE(CodeSnippets::is_valid_name(""));
	CHECK_FALSE(CodeSnippets::is_valid_name("two words"));
	CHECK_FALSE(CodeSnippets::is_valid_name("tab\tname"));
}

static CodeEdit *make_edit(const String &in_text) {
	CodeEdit *edit = heap_new(CodeEdit);
	Stage::get_singleton()->get_root()->add_child(edit);
	edit->set_text(in_text);
	edit->set_caret_line(edit->get_line_count() - 1);
	edit->set_caret_column(edit->get_line(edit->get_caret_line()).length());
	return edit;
}

static Ref<InputEventKey> make_tab(bool in_shift = false) {
	Ref<InputEventKey> key = InputEventKey::create_reference(in_shift ? (Key::TAB | KeyModifierMask::SHIFT) : Key::TAB);
	key->set_pressed(true);
	return key;
}

TEST_CASE("[Stage][Editor][CodeSnippets] A typed name expands with the words that follow it") {
	CodeEdit *edit = make_edit("void f() {\n\tfor i 10");
	CodeSnippetTool *snippets = heap_new(CodeSnippetTool(edit));
	snippets->set_group("shader");
	Stage::get_singleton()->get_root()->add_child(snippets);

	CHECK(snippets->expand_typed_name());
	CHECK(edit->get_text() == "void f() {\n\tfor (int i = 0; i < 10; i++) {\n\t\t\n\t}");
	CHECK(edit->get_caret_line() == 2);
	CHECK(edit->get_caret_column() == 2);
	edit->undo();
	CHECK(edit->get_text() == "void f() {\n\tfor i 10");

	heap_delete(snippets);
	heap_delete(edit);
}

TEST_CASE("[Stage][Editor][CodeSnippets] A name that is not a snippet, or a selection, expands nothing") {
	CodeEdit *edit = make_edit("zzz");
	CodeSnippetTool *snippets = heap_new(CodeSnippetTool(edit));
	Stage::get_singleton()->get_root()->add_child(snippets);
	CHECK_FALSE(snippets->expand_typed_name());
	edit->set_text("block");
	edit->select_all();
	CHECK_FALSE(snippets->expand_typed_name());
	CHECK(edit->get_text() == "block");
	edit->set_text("  ");
	edit->set_caret_column(2);
	CHECK_FALSE(snippets->expand_typed_name());

	heap_delete(snippets);
	heap_delete(edit);
}

TEST_CASE("[Stage][Editor][CodeSnippets] A snippet uses the spaces of an editor that indents with spaces") {
	CodeEdit *edit = make_edit("  if");
	edit->set_indent_using_spaces(true);
	edit->set_indent_size(2);
	CodeSnippetTool *snippets = heap_new(CodeSnippetTool(edit));
	snippets->set_group("shader");
	Stage::get_singleton()->get_root()->add_child(snippets);
	REQUIRE(snippets->expand_typed_name());
	CHECK(edit->get_text() == "  if (true) {\n    \n  }");

	heap_delete(snippets);
	heap_delete(edit);
}

TEST_CASE("[Stage][Editor][CodeSnippets] Tab walks the holes, keeps the text typed in one, and ends at the last") {
	CodeEdit *edit = make_edit("uniform");
	CodeSnippetTool *snippets = heap_new(CodeSnippetTool(edit));
	snippets->set_group("shader");
	Stage::get_singleton()->get_root()->add_child(snippets);
	REQUIRE(snippets->expand_typed_name());
	CHECK(edit->get_text() == "uniform float amount = 0.0;");
	CHECK(edit->get_selected_text() == "float");

	CHECK(snippets->handle_key(make_tab()));
	CHECK(edit->get_selected_text() == "amount");
	edit->insert_text_at_caret("size");
	CHECK(snippets->handle_key(make_tab()));
	CHECK(edit->get_selected_text() == "0.0");

	CHECK(snippets->handle_key(make_tab(true)));
	CHECK(edit->get_selected_text() == "size");
	CHECK(snippets->handle_key(make_tab()));
	CHECK(snippets->handle_key(make_tab()));
	CHECK(edit->get_text() == "uniform float size = 0.0;");
	CHECK_FALSE(edit->has_selection());
	CHECK(edit->get_caret_column() == String("uniform float size = 0.0;").length());
	CHECK_FALSE(snippets->handle_key(make_tab()));

	heap_delete(snippets);
	heap_delete(edit);
}

TEST_CASE("[Stage][Editor][CodeSnippets] Tab is left alone when no walk is on or the caret has left the hole") {
	CodeEdit *edit = make_edit("a\nuniform");
	CodeSnippetTool *snippets = heap_new(CodeSnippetTool(edit));
	snippets->set_group("shader");
	Stage::get_singleton()->get_root()->add_child(snippets);
	CHECK_FALSE(snippets->handle_key(make_tab()));
	REQUIRE(snippets->expand_typed_name());
	edit->set_caret_line(0);
	CHECK_FALSE(snippets->handle_key(make_tab()));
	CHECK_FALSE(snippets->handle_key(make_tab()));
	Ref<InputEventKey> other = InputEventKey::create_reference(Key::A);
	other->set_pressed(true);
	CHECK_FALSE(snippets->handle_key(other));

	heap_delete(snippets);
	heap_delete(edit);
}

TEST_CASE("[Stage][Editor][CodeSnippets] Tab is left alone when the caret moved within the line of the hole") {
	CodeEdit *edit = make_edit("uniform");
	CodeSnippetTool *snippets = heap_new(CodeSnippetTool(edit));
	snippets->set_group("shader");
	Stage::get_singleton()->get_root()->add_child(snippets);
	REQUIRE(snippets->expand_typed_name());
	edit->set_caret_column(0);
	CHECK_FALSE(snippets->handle_key(make_tab()));
	CHECK_FALSE(snippets->handle_key(make_tab()));

	heap_delete(snippets);
	heap_delete(edit);
}

TEST_CASE("[Stage][Editor][CodeSnippets] A selected block is saved without the depth it had and expands at any depth") {
	CodeEdit *edit = make_edit("\t\tif (a) {\n\t\t\tb();\n\t\t}\n\t\t");
	CodeSnippetTool *snippets = heap_new(CodeSnippetTool(edit));
	Stage::get_singleton()->get_root()->add_child(snippets);
	edit->select(0, 2, 2, 3);
	const String body = snippets->get_selection_as_body();
	CHECK(body == "if (a) {\n\tb();\n}");

	edit->deselect();
	edit->set_caret_line(3);
	edit->set_caret_column(2);
	snippets->insert(make_snippet("x", body));
	CHECK(edit->get_text() == "\t\tif (a) {\n\t\t\tb();\n\t\t}\n\t\tif (a) {\n\t\t\tb();\n\t\t}");

	heap_delete(snippets);
	heap_delete(edit);
}

TEST_CASE("[Stage][Editor][CodeSnippets] A snippet with {selection} wraps the selected text") {
	CodeEdit *edit = make_edit("a();\nb();");
	CodeSnippetTool *snippets = heap_new(CodeSnippetTool(edit));
	Stage::get_singleton()->get_root()->add_child(snippets);
	edit->select_all();
	snippets->insert(make_snippet("block", "{\n\t{selection}|CURSOR|\n}"));
	CHECK(edit->get_text() == "{\n\ta();\nb();\n}");
	CHECK(edit->get_caret_line() == 2);
	CHECK(edit->get_caret_column() == 4);

	heap_delete(snippets);
	heap_delete(edit);
}

TEST_CASE("[Stage][Editor][CodeSnippets] A saved selection is a project snippet that expands back") {
	const String scratch = TestUtils::get_temp_path("code_snippets");
	DirAccess::make_dir_recursive_absolute(scratch);
	// A file left by an earlier run would fail the first check.
	const String leftover = scratch.path_join(".code_snippets.json");
	if (FileAccess::exists(leftover)) {
		DirAccess::remove_file_or_error(leftover);
	}
	const String old_resource_path = TestProjectSettingsInternalsAccessor::resource_path();
	TestProjectSettingsInternalsAccessor::resource_path() = scratch;

	CodeEdit *edit = make_edit("color = {x};");
	CodeSnippetTool *snippets = heap_new(CodeSnippetTool(edit));
	snippets->set_group("shader");
	Stage::get_singleton()->get_root()->add_child(snippets);

	CHECK(snippets->save_snippet("two words", "x") == ERR_INVALID_PARAMETER);
	CHECK(snippets->save_snippet("empty", "") == ERR_INVALID_PARAMETER);
	CHECK_FALSE(FileAccess::exists("res://.code_snippets.json"));
	CHECK(snippets->save_snippet("pair", "color = {x};") == OK);
	const Dictionary file = JSON::parse_string(FileAccess::get_file_as_string("res://.code_snippets.json"));
	REQUIRE(file.has("pair"));
	CHECK(Dictionary(file["pair"])["group"] == "shader");

	edit->set_text("pair");
	edit->set_caret_column(4);
	CHECK(snippets->expand_typed_name());
	CHECK(edit->get_text() == "color = {x};");

	// A file that is not JSON is left as it is.
	Ref<FileAccess> broken = FileAccess::open("res://.code_snippets.json", FileAccess::WRITE);
	broken->store_string("not json");
	broken.unref();
	MUTE_ERROR_PRINTING;
	CHECK(snippets->save_snippet("more", "y") == ERR_FILE_CORRUPT);
	UNMUTE_ERROR_PRINTING;
	CHECK(FileAccess::get_file_as_string("res://.code_snippets.json") == "not json");

	heap_delete(snippets);
	heap_delete(edit);
	TestProjectSettingsInternalsAccessor::resource_path() = old_resource_path;
}

} // namespace TestCodeSnippets

#endif // TOOLS_ENABLED

/**************************************************************************/
/*  test_todo_scanner.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_todo_scanner)

#ifdef TOOLS_ENABLED

#include "editor/docks/todo_scanner.h"

namespace TestTodoScanner {

static Vector<TodoItem> scan(const String &in_text, const Vector<String> &in_delimiters = { "//", "/* */" }) {
	return TodoScanner::scan_text("res://a.cs", in_text, in_delimiters);
}

TEST_CASE("[Editor][TodoScanner] A line comment gives its marker, words, path and line") {
	const Vector<TodoItem> items = scan("int a;\n// TODO: walk the dog\n");
	REQUIRE(items.size() == 1);
	CHECK(items[0].marker == "TODO");
	CHECK(items[0].text == "walk the dog");
	CHECK(items[0].path == "res://a.cs");
	CHECK(items[0].line == 2);
}

TEST_CASE("[Editor][TodoScanner] Only a capital marker at the start of a comment counts") {
	CHECK(scan("// the TODO word\n").is_empty());
	CHECK(scan("// todo: lower case\n").is_empty());
	CHECK(scan("// TODOS are listed\n").is_empty());
	CHECK(scan("int TODO = 1;\n").is_empty());
}

TEST_CASE("[Editor][TodoScanner] A marker with no words gives empty text") {
	const Vector<TodoItem> items = scan("// FIXME\n");
	REQUIRE(items.size() == 1);
	CHECK(items[0].marker == "FIXME");
	CHECK(items[0].text.is_empty());
}

TEST_CASE("[Editor][TodoScanner] Separators after the marker are dropped") {
	const Vector<TodoItem> items = scan("//TODO - fix this\n");
	REQUIRE(items.size() == 1);
	CHECK(items[0].text == "fix this");
}

TEST_CASE("[Editor][TodoScanner] A block comment is read across lines") {
	const Vector<TodoItem> items = scan("/*\n * FIXME: broken\n */\nint a;\n");
	REQUIRE(items.size() == 1);
	CHECK(items[0].marker == "FIXME");
	CHECK(items[0].line == 2);
}

TEST_CASE("[Editor][TodoScanner] Code after a closed block comment is not a comment") {
	CHECK(scan("/* x */ int TODO = 1;\n").is_empty());
}

TEST_CASE("[Editor][TodoScanner] One line can hold two marked comments") {
	const Vector<TodoItem> items = scan("int a; /* HACK one */ // TODO two\n");
	REQUIRE(items.size() == 2);
	CHECK(items[0].marker == "HACK");
	CHECK(items[0].text == "one");
	CHECK(items[1].marker == "TODO");
	CHECK(items[1].text == "two");
}

TEST_CASE("[Editor][TodoScanner] Windows line endings keep the numbering") {
	const Vector<TodoItem> items = scan("int a;\r\nint b;\r\n// HACK later\r\n");
	REQUIRE(items.size() == 1);
	CHECK(items[0].line == 3);
	CHECK(items[0].text == "later");
}

TEST_CASE("[Editor][TodoScanner] A language with a hash comment is read by its delimiters") {
	const Vector<TodoItem> items = scan("x = 1 # TODO: later\n// TODO not a comment here\n", { "#" });
	REQUIRE(items.size() == 1);
	CHECK(items[0].line == 1);
}

TEST_CASE("[Editor][TodoScanner] BUG, XXX and NOTE are markers and keep the dock order") {
	const Vector<TodoItem> items = scan("// NOTE: a\n// XXX b\n// BUG: c\n");
	REQUIRE(items.size() == 3);
	CHECK(items[0].marker == "NOTE");
	CHECK(items[1].marker == "XXX");
	CHECK(items[2].marker == "BUG");
	const Vector<String> markers = TodoScanner::get_markers();
	CHECK(markers.find("BUG") < markers.find("HACK"));
	CHECK(markers.find("HACK") < markers.find("NOTE"));
}

TEST_CASE("[Editor][TodoScanner] A language with no delimiters has no comments") {
	CHECK(scan("// TODO: x\n", Vector<String>()).is_empty());
}

} // namespace TestTodoScanner

#endif // TOOLS_ENABLED

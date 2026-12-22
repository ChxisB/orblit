/**************************************************************************/
/*  test_debugger_text.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_debugger_text)

#ifdef TOOLS_ENABLED

#include "editor/debugger/debugger_text.h"
#include "scene/ui/tree.h"

namespace TestDebuggerText {

static DebuggerMarshalls::OutputError script_error() {
	DebuggerMarshalls::OutputError error;
	error.source_file = "res://actors/player.gd";
	error.source_line = 12;
	error.source_func = "go";
	error.error = "Plain message";
	ScriptLanguage::StackInfo frame;
	frame.file = "res://actors/player.gd";
	frame.func = "_ready";
	frame.line = 3;
	error.callstack.push_back(frame);
	return error;
}

TEST_CASE("[Editor][Debugger] A frame shows the file name, the line and the function") {
	ScriptLanguage::StackInfo frame = script_error().callstack[0];
	CHECK(DebuggerText::stack_frame(frame) == "player.gd:3 @ _ready()");
	frame.func = "lambda(x)";
	CHECK(DebuggerText::stack_frame(frame) == "player.gd:3 @ lambda(x)");
}

TEST_CASE("[Editor][Debugger] An error is titled by where it came from") {
	DebuggerMarshalls::OutputError error = script_error();
	CHECK(DebuggerText::error_title(error) == "go: Plain message");
	error.error_descr = "Long message";
	error.source_file = "core/thing.cpp";
	// The script frame wins over the engine function.
	CHECK(DebuggerText::error_title(error) == "player.gd:3 @ _ready(): Long message");
	error.callstack.clear();
	CHECK(DebuggerText::error_title(error) == "go: Long message");
	error.source_func = "";
	CHECK(DebuggerText::error_title(error) == "Long message");
}

TEST_CASE("[Editor][Debugger] A source row reads back into a file and a line") {
	DebuggerMarshalls::OutputError error = script_error();
	CHECK(DebuggerText::error_source(error) == "player.gd:12 @ go()");
	error.source_file = "core/thing.cpp";
	error.source_func = "";
	CHECK(DebuggerText::error_source(error) == "core/thing.cpp:12");

	DebuggerText::SourceReference reference;
	REQUIRE(DebuggerText::parse_source_reference("core/thing.cpp:42 @ Thing::go()", reference));
	CHECK(reference.file == "core/thing.cpp");
	CHECK(reference.line == 42);
	CHECK_FALSE(DebuggerText::parse_source_reference("core/thing.cpp @ go()", reference));

	CHECK(DebuggerText::source_url(reference, "abc123", "2.0") == "https://github.com/ChxisB/orblit/blob/abc123/core/thing.cpp#L42");
	CHECK(DebuggerText::source_url(reference, "", "2.0") == "https://github.com/ChxisB/orblit/blob/2.0-stable/core/thing.cpp#L42");
}

TEST_CASE("[SceneTree][Editor][Debugger] A copied error keeps its rows under the message") {
	Tree *tree = heap_new(Tree);
	tree->set_columns(2);
	TreeItem *root = tree->create_item();
	TreeItem *error = tree->create_item(root);
	error->set_text(0, "0:00:01");
	error->set_text(1, "Broke");
	TreeItem *row = tree->create_item(error);
	row->set_text(0, "Source:");
	row->set_text(1, "thing.cpp:42");

	CHECK(DebuggerText::error_report(error) == "0:00:01   Broke\n  Source:   thing.cpp:42\n");
	error->set_meta("_is_warning", true);
	CHECK(DebuggerText::error_report(error).begins_with("W 0:00:01"));
	error->remove_meta("_is_warning");
	error->set_meta("_is_error", true);
	CHECK(DebuggerText::error_report(error).begins_with("E 0:00:01"));

	heap_delete(tree);
}

TEST_CASE("[Editor][Debugger] A monitor with a shorter history leaves its cells empty") {
	List<float> longer;
	longer.push_back(1.5);
	longer.push_back(2.5);
	List<float> shorter;
	shorter.push_back(8.5);
	DebuggerText::MonitorCursors cursors = { longer.back(), shorter.back() };
	Vector<String> row;
	row.resize(2);

	REQUIRE(DebuggerText::has_samples(cursors));
	DebuggerText::take_monitor_row(cursors, row);
	CHECK(row[0] == "2.5");
	CHECK(row[1] == "8.5");
	REQUIRE(DebuggerText::has_samples(cursors));
	DebuggerText::take_monitor_row(cursors, row);
	CHECK(row[0] == "1.5");
	CHECK(row[1] == "");
	CHECK_FALSE(DebuggerText::has_samples(cursors));
}

} // namespace TestDebuggerText

#endif // TOOLS_ENABLED

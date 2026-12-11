/**************************************************************************/
/*  test_script_editor_rules.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_script_editor_rules)

#ifdef TOOLS_ENABLED

#include "editor/script/script_editor_rules.h"

namespace TestScriptEditorRules {

using namespace ScriptEditorRules;

static Vector<String> to_vector(const List<String> &in_list) {
	Vector<String> out;
	for (const String &item : in_list) {
		out.push_back(item);
	}
	return out;
}

// Runs the repeat search on plain numbers, where equal numbers are the same place.
static bool find_repeat_in(const Vector<int> &in_places, HistoryRepeat &out_repeat) {
	return find_history_repeat(
			in_places.size(), [&](int in_a, int in_b) { return in_places[in_a] == in_places[in_b]; }, &out_repeat);
}

TEST_CASE("[Editor] External editor flags split on spaces") {
	bool has_file = false;
	const Vector<String> args = to_vector(expand_external_editor_flags("--goto {file}:3:4 --reuse", "/a/b.gd", "/proj", &has_file));
	REQUIRE(args.size() == 3);
	CHECK(args[0] == "--goto");
	CHECK(args[1] == "/a/b.gd:3:4");
	CHECK(args[2] == "--reuse");
	CHECK(has_file);
}

TEST_CASE("[Editor] Quotes keep an external editor argument together") {
	bool has_file = false;
	const Vector<String> args = to_vector(expand_external_editor_flags("--folder \"{project}/my dir\" {file}", "/a b/c.gd", "/p q", &has_file));
	REQUIRE(args.size() == 3);
	CHECK(args[0] == "--folder");
	CHECK(args[1] == "/p q/my dir");
	CHECK(args[2] == "/a b/c.gd");
	CHECK(has_file);
}

TEST_CASE("[Editor] A flag string without a file placeholder leaves the file flag unset") {
	bool has_file = false;
	const Vector<String> args = to_vector(expand_external_editor_flags("--new-window {project}", "/a.gd", "/proj", &has_file));
	REQUIRE(args.size() == 2);
	CHECK(args[1] == "/proj");
	CHECK_FALSE(has_file);
}

TEST_CASE("[Editor] An empty project folder removes the project placeholder") {
	bool has_file = false;
	const Vector<String> args = to_vector(expand_external_editor_flags("-p {project} {file}", "/a.gd", "", &has_file));
	REQUIRE(args.size() == 3);
	CHECK(args[1] == "");
	CHECK(args[2] == "/a.gd");
}

TEST_CASE("[Editor] The history search finds the newest repeated block") {
	HistoryRepeat repeat;
	const Vector<int> places = { 1, 2, 3, 2, 3, 4 };
	REQUIRE(find_repeat_in(places, repeat));
	CHECK(repeat.first == 1);
	CHECK(repeat.length == 2);
}

TEST_CASE("[Editor] The history search prefers the short block at the newest end") {
	HistoryRepeat repeat;
	const Vector<int> places = { 5, 7, 7 };
	REQUIRE(find_repeat_in(places, repeat));
	CHECK(repeat.first == 1);
	CHECK(repeat.length == 1);
}

TEST_CASE("[Editor] A history with no repeat reports none") {
	HistoryRepeat repeat;
	CHECK_FALSE(find_repeat_in(Vector<int>(), repeat));
	CHECK_FALSE(find_repeat_in(Vector<int>{ 4 }, repeat));
	CHECK_FALSE(find_repeat_in(Vector<int>{ 1, 2, 3, 4 }, repeat));
}

TEST_CASE("[Editor] A position moves with the block that leaves the history") {
	CHECK(position_after_removal(2, 5, 3) == 2);
	CHECK(position_after_removal(5, 5, 3) == 5);
	CHECK(position_after_removal(7, 5, 3) == 5);
	CHECK(position_after_removal(8, 5, 3) == 5);
	CHECK(position_after_removal(9, 5, 3) == 6);
}

TEST_CASE("[Editor] A history position stays inside the history") {
	CHECK(clamp_history_position(3, 0) == -1);
	CHECK(clamp_history_position(5, 3) == 2);
	CHECK(clamp_history_position(-4, 3) == -1);
	CHECK(clamp_history_position(1, 3) == 1);
}

} // namespace TestScriptEditorRules

#endif // TOOLS_ENABLED

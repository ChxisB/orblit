/**************************************************************************/
/*  test_find_in_files_rules.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_find_in_files_rules)

#ifdef TOOLS_ENABLED

#include "editor/script/find_in_files_rules.h"

namespace TestFindInFilesRules {

using namespace find_in_files_rules;

static Vector<int> begins(const String &p_line, const Query &p_query) {
	Vector<int> found;
	Match match;
	while (find_match(p_line, p_query, match.end, match)) {
		found.push_back(match.begin);
	}
	return found;
}

TEST_CASE("[Editor][FindInFilesRules] Matches do not overlap and can ignore case") {
	CHECK(begins("aaaa", { "aa", false, false }) == Vector<int>({ 0, 2 }));
	CHECK(begins("Foo foo FOO", { "foo", false, false }) == Vector<int>({ 0, 4, 8 }));
	CHECK(begins("Foo foo FOO", { "foo", true, false }) == Vector<int>({ 4 }));
	CHECK(begins("abc", { "", false, false }).is_empty());
}

TEST_CASE("[Editor][FindInFilesRules] Whole words are bounded by symbols or the line ends") {
	const Query word = { "id", true, true };
	CHECK(begins("id = grid + id2 + _id + (id)", word) == Vector<int>({ 0, 25 }));
	CHECK(begins("id", word) == Vector<int>({ 0 }));
}

TEST_CASE("[Editor][FindInFilesRules] A replace is refused once the line has changed") {
	const Query query = { "old", true, false };
	const Match match = { 4, 7 };

	String line = "var old = 1";
	CHECK(replace_match(line, query, match, "fresh"));
	CHECK(line == "var fresh = 1");

	// Only a later match is left, which is not the one that was listed.
	String moved = "var x = old";
	CHECK_FALSE(replace_match(moved, query, match, "fresh"));
	CHECK(moved == "var x = old");

	String gone = "var";
	CHECK_FALSE(replace_match(gone, query, match, "fresh"));
	CHECK(gone == "var");
}

TEST_CASE("[Editor][FindInFilesRules] A result row drops the indent and keeps the column") {
	const ResultRow row = make_result_row("\t\tvar old = 1", 7, 6);
	CHECK(row.text == "  7: var old = 1");
	CHECK(row.text.substr(row.column, 3) == "old");
	CHECK(preview_row(row, { 6, 9 }, "fresh") == "  7: var oldfresh = 1");
}

TEST_CASE("[Editor][FindInFilesRules] Filters match extensions, folders and res:// paths") {
	const HashSet<String> wildcards = parse_wildcards(".gd,addons/,./docs,,*tmp*");
	CHECK(wildcards.size() == 4);
	CHECK(wildcards.has("*.gd/*"));
	CHECK(wildcards.has("*/addons/*"));
	// "./" means the project root, so this one matches only there.
	CHECK(wildcards.has("*/res://docs/*"));
	CHECK(matches_any(wildcards, "res://docs/a.txt", true));
	CHECK_FALSE(matches_any(wildcards, "res://game/docs/a.txt", true));
	CHECK(wildcards.has("*tmp*"));

	CHECK(matches_any(wildcards, "res://player.gd", true));
	CHECK(matches_any(wildcards, "res://addons/a/b.cs", true));
	CHECK_FALSE(matches_any(wildcards, "res://my_addons/b.cs", true));
	CHECK_FALSE(matches_any(wildcards, "res://Player.GD", true));
	CHECK(matches_any(wildcards, "res://Player.GD", false));
	CHECK_FALSE(matches_any(parse_wildcards(""), "res://player.gd", false));
}

TEST_CASE("[Editor][FindInFilesRules] The lookup mark goes before the column") {
	const String source = mark_for_lookup({ "one", "two" }, 1, 1);
	CHECK(source == String("one\nt") + String::chr(0xFFFF) + "wo");
}

TEST_CASE("[Editor][FindInFilesRules] Symbols are the same only when every part agrees") {
	EditorLanguage::LookupResult symbol;
	symbol.class_name = "Player";
	symbol.class_member = "health";
	symbol.location = 3;
	EditorLanguage::LookupResult other = symbol;
	CHECK(names_same_symbol(symbol, other));
	other.location = 4;
	CHECK_FALSE(names_same_symbol(symbol, other));
	other = symbol;
	other.script_path = "res://other.gd";
	CHECK_FALSE(names_same_symbol(symbol, other));
}

} // namespace TestFindInFilesRules

#endif // TOOLS_ENABLED

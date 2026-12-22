/**************************************************************************/
/*  test_script_text_editor_rules.cpp                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_script_text_editor_rules)

#ifdef TOOLS_ENABLED

#include "editor/script/script_text_editor_drop_rules.h"
#include "editor/script/script_text_editor_rules.h"

namespace TestScriptTextEditorRules {

TEST_CASE("[Editor][ScriptText] A delimiter splits into its opening and closing text") {
	const ScriptTextRules::Delimiter line_comment = ScriptTextRules::split_delimiter("#");
	CHECK(line_comment.open == "#");
	CHECK(line_comment.close.is_empty());

	const ScriptTextRules::Delimiter block_comment = ScriptTextRules::split_delimiter("/* */");
	CHECK(block_comment.open == "/*");
	CHECK(block_comment.close == "*/");
}

TEST_CASE("[Editor][ScriptText] A function entry gives a name and a line from zero") {
	CHECK(ScriptTextRules::function_name("Inner.run:12") == "Inner.run");
	CHECK(ScriptTextRules::function_line("Inner.run:12") == 11);
	CHECK(ScriptTextRules::unqualified_name("Outer.Inner.run") == "run");
	CHECK(ScriptTextRules::unqualified_name("run") == "run");
}

TEST_CASE("[Editor][ScriptText] A span is moved to positions that exist in the text") {
	const auto length_of = [](int in_line) { return in_line * 10; };

	const ScriptTextRules::Span inside = ScriptTextRules::clamp_span(2, 3, 4, 6, 8, length_of);
	CHECK(inside.start_line == 1);
	CHECK(inside.start_column == 2);
	CHECK(inside.end_line == 3);
	CHECK(inside.end_column == 5);

	const ScriptTextRules::Span past_end = ScriptTextRules::clamp_span(9, 1, 12, 4, 5, length_of);
	CHECK(past_end.start_line == 4);
	CHECK(past_end.end_line == 4);
	CHECK(past_end.end_column == 40);

	// A range that ends on the last line runs to the end of that line.
	const ScriptTextRules::Span last_line = ScriptTextRules::clamp_span(5, 1, 5, 3, 5, length_of);
	CHECK(last_line.end_column == 40);
}

TEST_CASE("[Editor][ScriptText] Both ends of a span count as inside") {
	ScriptTextRules::Span span;
	span.start_line = 1;
	span.start_column = 2;
	span.end_line = 3;
	span.end_column = 5;
	CHECK(ScriptTextRules::span_contains(1, 2, span));
	CHECK(ScriptTextRules::span_contains(2, 0, span));
	CHECK(ScriptTextRules::span_contains(3, 5, span));
	CHECK_FALSE(ScriptTextRules::span_contains(1, 1, span));
	CHECK_FALSE(ScriptTextRules::span_contains(3, 6, span));
	CHECK_FALSE(ScriptTextRules::span_contains(0, 9, span));
	CHECK_FALSE(ScriptTextRules::span_contains(4, 0, span));
}

TEST_CASE("[Editor][ScriptText] A safe stretch carries on over comments and blank lines only") {
	HashSet<int> safe;
	safe.insert(1);
	safe.insert(3);
	const auto is_filler = [](int in_line) { return in_line == 1 || in_line == 4; };

	const Vector<bool> flags = ScriptTextRules::safe_number_lines(5, safe, is_filler);
	REQUIRE(flags.size() == 5);
	CHECK(flags[0]);
	CHECK(flags[1]);
	CHECK(flags[2]);
	CHECK_FALSE(flags[3]);
	CHECK_FALSE(flags[4]);
}

TEST_CASE("[Editor][ScriptText] An ignored warning joins an annotation or starts a new line") {
	const String above = "@warning_ignore(\"unused_variable\")";
	CHECK(ScriptTextRules::has_ignore_annotation(above));
	CHECK_FALSE(ScriptTextRules::has_ignore_annotation("var x = 1"));

	const ScriptTextRules::IgnoreEdit joined = ScriptTextRules::extend_ignore_annotation(above, "shadowed_variable", "\"");
	CHECK(joined.text == ", \"shadowed_variable\"");
	CHECK(joined.column == above.length() - 1);

	ScriptTextRules::IndentStyle indent;
	indent.level = 8;
	indent.size = 4;
	indent.spaces = true;
	CHECK(ScriptTextRules::new_ignore_line("unused", "\"", indent) == "        @warning_ignore(\"unused\")");
	indent.spaces = false;
	CHECK(ScriptTextRules::new_ignore_line("unused", "'", indent) == "\t\t@warning_ignore('unused')");
}

TEST_CASE("[Editor][ScriptDrop] Text is quoted in the style of the project") {
	CHECK(ScriptDropRules::quote("a\"b", false) == "\"a\\\"b\"");
	CHECK(ScriptDropRules::quote("it's", false) == "\"it's\"");
	CHECK(ScriptDropRules::quote("it's", true) == "'it\\'s'");
}

TEST_CASE("[Editor][ScriptDrop] A path with a segment that is no identifier is quoted") {
	CHECK(ScriptDropRules::path_text("Player/Sprite", true, false) == "Player/Sprite");
	CHECK(ScriptDropRules::path_text("Player/My Sprite", true, false) == "\"Player/My Sprite\"");
	CHECK(ScriptDropRules::path_text("Player/9lives", false, true) == "'Player/9lives'");
}

TEST_CASE("[Editor][ScriptDrop] A resource gives a name from itself or from its file") {
	CHECK(ScriptDropRules::constant_name("", "res://art/hero_sprite.png", false) == "HERO_SPRITE");
	CHECK(ScriptDropRules::constant_name("", "res://scripts/player_controller.gd", true) == "PlayerController");
	CHECK(ScriptDropRules::variable_name("", "res://art/Hero Sprite.png") == "hero_sprite");
	CHECK(ScriptDropRules::variable_name("Hero Sprite", "res://art/other.png") == "hero_sprite");
}

TEST_CASE("[Editor][ScriptDrop] A preload is written with or without a constant") {
	CHECK(ScriptDropRules::preload_call("res://a.png", false) == "preload(\"res://a.png\")");
	CHECK(ScriptDropRules::preload_constant("A", "res://a.png", true) == "const A = preload('res://a.png')");
}

TEST_CASE("[Editor][ScriptDrop] Dropped files are joined by a comma or by lines at the indent") {
	ScriptDropRules::Indent indent;
	indent.level = 8;
	indent.tab_size = 4;
	indent.spaces = true;
	CHECK(ScriptDropRules::list_separator(false, indent) == ", ");
	CHECK(ScriptDropRules::list_separator(true, indent) == "\n        ");
	indent.spaces = false;
	CHECK(ScriptDropRules::list_separator(true, indent) == "\n\t\t");
}

} // namespace TestScriptTextEditorRules

#endif // TOOLS_ENABLED

/**************************************************************************/
/*  test_script_text_editor_color_rules.cpp                               */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_script_text_editor_color_rules)

#ifdef TOOLS_ENABLED

#include "editor/script/script_text_editor_color_rules.h"

namespace TestScriptTextEditorColorRules {

using namespace ScriptColorRules;

static bool close_to(const Color &in_a, const Color &in_b, float in_tolerance) {
	return Math::abs(in_a.r - in_b.r) <= in_tolerance && Math::abs(in_a.g - in_b.g) <= in_tolerance && Math::abs(in_a.b - in_b.b) <= in_tolerance && Math::abs(in_a.a - in_b.a) <= in_tolerance;
}

TEST_CASE("[Editor][ScriptColor] A constructor with four numbers is found with its columns") {
	const Vector<Literal> found = find_literals("var c = Color(0.5, 0.25, 1, 0.5)");
	REQUIRE(found.size() == 1);
	CHECK(found[0].column == 8);
	CHECK(found[0].last_column == 31);
	CHECK(found[0].form == Form::COMPONENTS);
	CHECK(found[0].color == Color(0.5, 0.25, 1, 0.5));
}

TEST_CASE("[Editor][ScriptColor] Three numbers get the default alpha of their form") {
	const Vector<Literal> opaque = find_literals("Color(1, 0, 0)");
	REQUIRE(opaque.size() == 1);
	CHECK(opaque[0].color == Color(1, 0, 0, 1));

	const Vector<Literal> bytes = find_literals("Color.from_rgba8(255, 0, 0)");
	REQUIRE(bytes.size() == 1);
	CHECK(bytes[0].form == Form::BYTES);
	CHECK(bytes[0].color == Color(1, 0, 0, 1));
}

TEST_CASE("[Editor][ScriptColor] Each constructor form has its own mode") {
	const Vector<Literal> hsv = find_literals("Color.from_hsv(0.0, 1.0, 1.0)");
	REQUIRE(hsv.size() == 1);
	CHECK(hsv[0].form == Form::HSV);
	CHECK(close_to(hsv[0].color, Color(1, 0, 0), 0.001f));

	const Vector<Literal> ok_hsl = find_literals("Color.from_ok_hsl(0.5, 0.5, 0.5, 1.0)");
	REQUIRE(ok_hsl.size() == 1);
	CHECK(ok_hsl[0].form == Form::OK_HSL);

	const Vector<Literal> text = find_literals("Color(\"#ff0000\")");
	REQUIRE(text.size() == 1);
	CHECK(text[0].form == Form::STRING);
	CHECK(text[0].color == Color(1, 0, 0, 1));

	const Vector<Literal> hex = find_literals("Color(0xff0000ff)");
	REQUIRE(hex.size() == 1);
	CHECK(hex[0].form == Form::HEX);
	CHECK(hex[0].color == Color(1, 0, 0, 1));

	const Vector<Literal> empty = find_literals("Color()");
	REQUIRE(empty.size() == 1);
	CHECK(empty[0].form == Form::COMPONENTS);
	CHECK(empty[0].color == Color());
}

TEST_CASE("[Editor][ScriptColor] A named constant is found when a symbol ends it") {
	const Vector<Literal> found = find_literals("modulate = Color.RED,");
	REQUIRE(found.size() == 1);
	CHECK(found[0].column == 11);
	CHECK(found[0].last_column == 19);
	CHECK(found[0].form == Form::COMPONENTS);
	CHECK(found[0].color == Color::get_named_color(Color::find_named_color("RED")));
}

TEST_CASE("[Editor][ScriptColor] A named constant is found whatever follows it") {
	CHECK(find_literals("modulate = Color.RED").size() == 1);
	CHECK(find_literals("modulate = Color.RED * fade(1)").size() == 1);
	CHECK(find_literals("modulate = Color (1, 0, 0)").size() == 1);
}

TEST_CASE("[Editor][ScriptColor] Text that only looks like a color is left alone") {
	CHECK(find_literals("MyColor(1, 0, 0)").is_empty());
	CHECK(find_literals("_Color(1, 0, 0)").is_empty());
	CHECK(find_literals("Color(r, g, b)").is_empty());
	CHECK(find_literals("Color(1, 0)").is_empty());
	CHECK(find_literals("Color(1, 0, 0, 1, 1)").is_empty());
	CHECK(find_literals("Color.something(1, 0, 0)").is_empty());
	CHECK(find_literals("Color(\"a\"b\")").is_empty());
	CHECK(find_literals("Color(0xzz0000ff)").is_empty());
	CHECK(find_literals("Color(").is_empty());
}

TEST_CASE("[Editor][ScriptColor] Every literal in a line is found") {
	const Vector<Literal> found = find_literals("Color(1, 0, 0), Color(0, 1, 0)");
	REQUIRE(found.size() == 2);
	CHECK(found[0].column == 0);
	CHECK(found[0].last_column == 13);
	CHECK(found[1].column == 16);
	CHECK(found[1].color == Color(0, 1, 0, 1));
}

TEST_CASE("[Editor][ScriptColor] The constructor texts follow the order of the forms") {
	const Color color(0.8f, 0.4f, 0.2f, 0.5f);
	const Vector<String> texts = constructor_texts(color);
	REQUIRE(texts.size() == 6);
	CHECK(texts[int(Form::COMPONENTS)].begins_with("Color(0.8, 0.4, 0.2, 0.5"));
	CHECK(texts[int(Form::STRING)] == "Color(\"" + color.to_html() + "\")");
	CHECK(texts[int(Form::HSV)].begins_with("Color.from_hsv("));
	CHECK(texts[int(Form::OK_HSL)].begins_with("Color.from_ok_hsl("));
	CHECK(texts[int(Form::BYTES)] == "Color.from_rgba8(204, 102, 51, 128)");
	CHECK(texts[int(Form::HEX)] == "Color(0x" + color.to_html() + ")");
}

TEST_CASE("[Editor][ScriptColor] A written constructor is read back with the same form") {
	const Color color(0.8f, 0.4f, 0.2f, 0.5f);
	const Vector<String> texts = constructor_texts(color);
	for (int i = 0; i < texts.size(); i++) {
		const Vector<Literal> found = find_literals(texts[i]);
		REQUIRE(found.size() == 1);
		CHECK(int(found[0].form) == i);
		CHECK(close_to(found[0].color, color, 0.02f));
	}
}

} // namespace TestScriptTextEditorColorRules

#endif // TOOLS_ENABLED

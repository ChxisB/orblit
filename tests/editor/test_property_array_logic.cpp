/**************************************************************************/
/*  test_property_array_logic.cpp                                         */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_property_array_logic)

#ifdef TOOLS_ENABLED

#include "core/variant/dictionary.h"
#include "editor/inspector/property_array_logic.h"

namespace TestPropertyArrayLogic {

Array make_elements(int in_count) {
	Array elements;
	for (int i = 0; i < in_count; i++) {
		Dictionary element;
		element["name"] = "item" + itos(i);
		element["weight"] = i * 10;
		elements.push_back(element);
	}
	return elements;
}

String weights_of(const Array &in_elements) {
	String text;
	for (int i = 0; i < in_elements.size(); i++) {
		text += itos(int(Dictionary(in_elements[i])["weight"])) + ";";
	}
	return text;
}

TEST_CASE("[Editor][PropertyArray] swap_path walks one neighbor at a time") {
	CHECK(property_array::swap_path(2, 2).is_empty());

	const Vector<Vector2i> down = property_array::swap_path(3, 1);
	REQUIRE(down.size() == 2);
	CHECK(down[0] == Vector2i(3, 2));
	CHECK(down[1] == Vector2i(2, 1));

	const Vector<Vector2i> up = property_array::swap_path(1, 3);
	REQUIRE(up.size() == 2);
	CHECK(up[0] == Vector2i(1, 2));
	CHECK(up[1] == Vector2i(2, 3));
}

TEST_CASE("[Editor][PropertyArray] apply_move adds a blank element") {
	Array elements = make_elements(3);
	property_array::apply_move(elements, -1, -1);
	REQUIRE(elements.size() == 4);
	Dictionary added = elements[3];
	CHECK(int(added["weight"]) == 0);
	CHECK(String(added["name"]).is_empty());

	property_array::apply_move(elements, -1, 1);
	REQUIRE(elements.size() == 5);
	CHECK(weights_of(elements) == "0;0;10;20;0;");
}

TEST_CASE("[Editor][PropertyArray] apply_move adds to an empty list") {
	Array elements;
	property_array::apply_move(elements, -1, -1);
	CHECK(elements.size() == 1);
	CHECK(Dictionary(elements[0]).is_empty());
}

TEST_CASE("[Editor][PropertyArray] apply_move removes an element") {
	Array elements = make_elements(4);
	property_array::apply_move(elements, 1, -1);
	CHECK(weights_of(elements) == "0;20;30;");
}

TEST_CASE("[Editor][PropertyArray] apply_move puts an element in front of the target") {
	Array elements = make_elements(4);
	property_array::apply_move(elements, 3, 1);
	CHECK(weights_of(elements) == "0;30;10;20;");

	elements = make_elements(4);
	property_array::apply_move(elements, 0, 3);
	CHECK(weights_of(elements) == "10;20;0;30;");

	elements = make_elements(4);
	property_array::apply_move(elements, 1, 4);
	CHECK(weights_of(elements) == "0;20;30;10;");
}

TEST_CASE("[Editor][PropertyArray] leading_digit_count stops at the first other character") {
	CHECK(property_array::leading_digit_count("") == 0);
	CHECK(property_array::leading_digit_count("name") == 0);
	CHECK(property_array::leading_digit_count("12/name") == 2);
	CHECK(property_array::leading_digit_count("7") == 1);
}

TEST_CASE("[Editor][PropertyArray] parse_options keeps defaults without settings") {
	Vector<String> parts;
	parts.push_back("Label");
	parts.push_back("prefix_");
	const property_array::Options options = property_array::parse_options(parts, 2, true);
	CHECK(options.page_size == 5);
	CHECK(options.movable);
	CHECK_FALSE(options.is_const);
	CHECK_FALSE(options.numbered);
	CHECK(options.foldable);
	CHECK(options.add_button_text == "Add Element");
	CHECK(options.swap_method.is_empty());
}

TEST_CASE("[Editor][PropertyArray] parse_options reads every setting") {
	Vector<String> parts;
	parts.push_back("Label");
	parts.push_back("prefix_");
	parts.push_back("page_size=12");
	parts.push_back("add_button_text= Add one ");
	parts.push_back("swap_method= swap_items ");
	parts.push_back("static");
	parts.push_back("const");
	parts.push_back("numbered");
	parts.push_back("unfoldable");
	const property_array::Options options = property_array::parse_options(parts, 2, true);
	CHECK(options.page_size == 12);
	CHECK(options.add_button_text == "Add one");
	CHECK(options.swap_method == "swap_items");
	CHECK_FALSE(options.movable);
	CHECK(options.is_const);
	CHECK(options.numbered);
	CHECK_FALSE(options.foldable);
}

TEST_CASE("[Editor][PropertyArray] parse_options skips the leading parts and malformed settings") {
	Vector<String> parts;
	parts.push_back("static");
	parts.push_back("page_size");
	parts.push_back("page_size=1=2");
	const property_array::Options options = property_array::parse_options(parts, 1, false);
	CHECK(options.movable);
	CHECK(options.page_size == 5);
	CHECK_FALSE(options.foldable);
}

} // namespace TestPropertyArrayLogic

#endif // TOOLS_ENABLED

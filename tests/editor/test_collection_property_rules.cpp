/**************************************************************************/
/*  test_collection_property_rules.cpp                                    */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_collection_property_rules)

#ifdef TOOLS_ENABLED

#include "core/variant/array.h"
#include "editor/inspector/collection_property_rules.h"

namespace TestCollectionPropertyRules {

using namespace collection_rules;

TEST_CASE("[CollectionPropertyRules] An element type is read from its hint") {
	CHECK(parse_element_type("").type == Variant::NIL);
	CHECK(parse_element_type("int").type == Variant::INT);
	CHECK(parse_element_type("int").hint == PROPERTY_HINT_NONE);

	const ElementType class_name = parse_element_type("Texture2D");
	CHECK(class_name.type == Variant::OBJECT);
	CHECK(class_name.hint == PROPERTY_HINT_RESOURCE_TYPE);
	CHECK(class_name.hint_string == "Texture2D");

	const ElementType hinted = parse_element_type(vformat("%d/%d:Curve", int(Variant::OBJECT), int(PROPERTY_HINT_RESOURCE_TYPE)));
	CHECK(hinted.type == Variant::OBJECT);
	CHECK(hinted.hint == PROPERTY_HINT_RESOURCE_TYPE);
	CHECK(hinted.hint_string == "Curve");

	const ElementType nested = parse_element_type(vformat("%d:%d:", int(Variant::ARRAY), int(Variant::INT)));
	CHECK(nested.type == Variant::ARRAY);
	CHECK(nested.hint == PROPERTY_HINT_NONE);
	CHECK(nested.hint_string == vformat("%d:", int(Variant::INT)));
}

TEST_CASE("[CollectionPropertyRules] Element types are named for the header") {
	CHECK(display_name(ElementType()) == "Variant");
	CHECK(display_name({ Variant::INT, PROPERTY_HINT_NONE, "" }) == "int");
	CHECK(display_name({ Variant::OBJECT, PROPERTY_HINT_RESOURCE_TYPE, "Curve" }) == "Curve");
	CHECK(display_name({ Variant::OBJECT, PROPERTY_HINT_ENTITY_TYPE, "Camera3D" }) == "Camera3D");
	CHECK(display_name({ Variant::OBJECT, PROPERTY_HINT_NONE, "Curve" }) == "Object");

	CHECK(native_class({ Variant::OBJECT, PROPERTY_HINT_RESOURCE_TYPE, "Resource" }) == StringName("Resource"));
	CHECK(native_class({ Variant::OBJECT, PROPERTY_HINT_RESOURCE_TYPE, "NotAClass" }) == StringName());
	CHECK(native_class({ Variant::INT, PROPERTY_HINT_NONE, "Resource" }) == StringName());
}

TEST_CASE("[CollectionPropertyRules] A preview moves the element types out of the name") {
	CHECK(make_labels("Array", "", true).name == "Array");
	CHECK(make_labels("Array", "int", false).name == "Array[int]");
	CHECK(make_labels("Array", "int", false).suffix.is_empty());
	CHECK(make_labels("Array", "int", true).name == "Array");
	CHECK(make_labels("Array", "int", true).suffix == "[int] ");
}

TEST_CASE("[CollectionPropertyRules] A preview shows only the contents") {
	Array typed;
	typed.set_typed(Variant::INT, StringName(), Variant());
	typed.push_back(1);
	typed.push_back(2);
	CHECK(array_preview(Variant(typed).get_construct_string(), "Array", true) == "[1, 2]");
	CHECK(array_preview("PackedInt32Array(1, 2)", "PackedInt32Array", false) == "1, 2");

	CHECK(dictionary_preview("{\n\"a\": 1\n}", false) == "{\"a\": 1}");
	CHECK(dictionary_preview("Dictionary[String, int]({\n\"a\": 1\n})", true) == "{\"a\": 1}");
	// A nested typed value keeps its own parentheses in an untyped dictionary.
	CHECK(dictionary_preview("{1: Array[int]([2])}", false) == "{1: Array[int]([2])}");
}

TEST_CASE("[CollectionPropertyRules] Pages hold a fixed number of elements") {
	CHECK(last_page(0, 20) == 0);
	CHECK(last_page(20, 20) == 0);
	CHECK(last_page(21, 20) == 1);
	CHECK(last_page(41, 20) == 2);
}

TEST_CASE("[CollectionPropertyRules] A dragged row moves a place for each row of travel") {
	CHECK(drag_step(5.0f, 2, 5, 20.0f).direction == 0);
	CHECK(drag_step(5.0f, 2, 5, 20.0f).travel_left == 5.0f);
	CHECK(drag_step(25.0f, 2, 5, 20.0f).direction == 1);
	CHECK(drag_step(25.0f, 2, 5, 20.0f).travel_left == 5.0f);
	CHECK(drag_step(-25.0f, 2, 5, 20.0f).direction == -1);
	CHECK(drag_step(-25.0f, 2, 5, 20.0f).travel_left == -5.0f);
}

TEST_CASE("[CollectionPropertyRules] Travel past either end is dropped") {
	CHECK(drag_step(-50.0f, 0, 5, 20.0f).direction == 0);
	CHECK(drag_step(-50.0f, 0, 5, 20.0f).travel_left == 0.0f);
	CHECK(drag_step(50.0f, 4, 5, 20.0f).direction == 0);
	CHECK(drag_step(50.0f, 4, 5, 20.0f).travel_left == 0.0f);
}

} // namespace TestCollectionPropertyRules

#endif // TOOLS_ENABLED

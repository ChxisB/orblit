/**************************************************************************/
/*  test_variant.cpp                                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_variant)

#include "core/variant/variant.h"
#include "core/variant/variant_parser.h"
#include "tests/core/variant/container_checks.h"

#include <limits>

namespace TestVariant {

using ContainerChecks::check_equality;

static String write_text(const Variant &in_value, bool in_pretty) {
	String text;
	CHECK(VariantWriter::write_to_string(in_value, text, in_pretty) == OK);
	return text;
}

static Variant parse_text(const String &in_text) {
	VariantParser::StreamString stream;
	stream.s = in_text;
	Variant parsed;
	String error_text;
	int error_line = 0;
	const Error result = VariantParser::parse(&stream, parsed, error_text, error_line);
	INFO("Parsing: ", in_text, " gave: ", error_text);
	CHECK(result == OK);
	return parsed;
}

// The value must be written as the given text. The text must parse back to an equal value of the
// same type, and writing that parsed value must give the same text again.
static void check_text_round_trip(const Variant &in_value, const String &in_text, bool in_pretty) {
	INFO("Round trip of: ", in_text);
	CHECK(write_text(in_value, in_pretty) == in_text);

	const Variant parsed = parse_text(in_text);
	CHECK(parsed.get_type() == in_value.get_type());
	CHECK(parsed == in_value);
	CHECK(write_text(parsed, in_pretty) == in_text);
}

TEST_CASE("[Variant] Integers keep their full 64 bit range in text") {
	const int64_t largest = std::numeric_limits<int64_t>::max();
	const int64_t just_above_int32 = int64_t(std::numeric_limits<int32_t>::max()) + 1;

	CHECK(write_text(just_above_int32, true) == "2147483648");
	CHECK(write_text(largest, true) == "9223372036854775807");
	CHECK(int64_t(parse_text("9223372036854775807")) == largest);

	// Text past the range must clamp to the largest value instead of wrapping around.
	// The conversion reports each overflow as an error, which the test expects.
	const char *too_large_texts[] = { "9223372036854775808", "1e100", "99999999999999999999" };
	MUTE_ERROR_PRINTING;
	for (const char *text : too_large_texts) {
		INFO("Text: ", text);
		CHECK(int64_t(parse_text(text)) == largest);
	}
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Variant] The largest double is written and parsed without overflow") {
	const double largest = std::numeric_limits<double>::max();
	const String text = write_text(largest, true);

	CHECK(text == "1.7976931348623157e+308");
	CHECK(double(parse_text(text)) == largest);
	CHECK(double(parse_text("1.0e+100")) == 1.0e+100);
}

// Two values of one type. `first` is checked for equality after the assignment and `second` is
// assigned afterwards to show that the target follows its source type on every assignment.
struct AssignmentSource {
	const char *label;
	Variant first;
	Variant second;
};

// A variable that held any other type must take both the value and the type of its source.
static void check_assignment_changes_type(const AssignmentSource &in_source) {
	Object placeholder_object;
	const Variant starting_values[] = {
		false,
		0,
		0.0f,
		"",
		Vector2(0, 0),
		Vector2i(0, 0),
		Vector3(0, 0, 0),
		Vector3i(0, 0, 0),
		Vector4(0, 0, 0, 0),
		Vector4i(0, 0, 0, 0),
		Rect2(),
		Rect2i(),
		Transform2D(),
		Transform3D(),
		Color(0.5f, 0.2f, 0.75f),
		Callable(),
		Plane(),
		Basis(),
		AABB(),
		Quaternion(),
		Projection(),
		RID(),
		&placeholder_object,
	};
	const Variant::Type source_type = in_source.first.get_type();

	for (const Variant &starting_value : starting_values) {
		if (starting_value.get_type() == source_type) {
			continue;
		}
		INFO("source " << in_source.label << ", target started as type " << int(starting_value.get_type()));

		Variant target = starting_value;
		Variant source = in_source.first;
		target = source;
		CHECK(target == in_source.first);

		source = in_source.second;
		target = source;
		CHECK(target.get_type() == source_type);
	}
}

TEST_CASE("[Variant] Assignment replaces the value and the type of the target") {
	SUBCASE("Bool") {
		check_assignment_changes_type({ "Bool", true, false });
	}
	SUBCASE("Int") {
		check_assignment_changes_type({ "Int", 2, -3 });
	}
	SUBCASE("Float") {
		check_assignment_changes_type({ "Float", 1.5f, -4.6f });
	}
	SUBCASE("String") {
		check_assignment_changes_type({ "String", "Hello", "Hello there" });
	}
	SUBCASE("Vector2") {
		check_assignment_changes_type({ "Vector2", Vector2(2.2f, 3.5f), Vector2(-5.4f, -7.9f) });
	}
	SUBCASE("Vector2i") {
		check_assignment_changes_type({ "Vector2i", Vector2i(2, 3), Vector2i(-5, -7) });
	}
	SUBCASE("Vector3") {
		check_assignment_changes_type({ "Vector3", Vector3(2.2f, 3.5f, 5.3f), Vector3(-5.4f, -7.9f, -2.1f) });
	}
	SUBCASE("Vector3i") {
		check_assignment_changes_type({ "Vector3i", Vector3i(2, 3, 5), Vector3i(-5, -7, -2) });
	}
	SUBCASE("Color") {
		check_assignment_changes_type({ "Color", Color(0.25f, 0.4f, 0.78f), Color(0.33f, 0.75f, 0.21f) });
	}
}

TEST_CASE("[Variant] A braced list builds an array") {
	const Variant list_value = { 3, 7, "word", false, { 2.5, 0.5 } };
	REQUIRE(list_value.get_type() == Variant::ARRAY);

	const Variant expected_items[] = { 3, 7, "word", false, Variant({ 2.5, 0.5 }) };
	const Array list = list_value;
	REQUIRE(list.size() == int(std_size(expected_items)));
	for (int i = 0; i < list.size(); i++) {
		INFO("Item ", i);
		CHECK(list[i] == expected_items[i]);
	}

	const PackedInt32Array packed = { 6, 5, 4 };
	const int expected_numbers[] = { 6, 5, 4 };
	REQUIRE(packed.size() == int(std_size(expected_numbers)));
	for (int i = 0; i < packed.size(); i++) {
		CHECK(packed[i] == expected_numbers[i]);
	}
}

TEST_CASE("[Variant] Vector2 text keeps enough digits to parse back exactly") {
	// The longest text depends on whether real_t is 32 or 64 bit.
#ifdef REAL_T_IS_DOUBLE
	const char *extreme_text = "Vector2(1.2345678987654322e+30, 1.2345678987654322e-10)";
#else
	const char *extreme_text = "Vector2(1.2345679e+30, 1.2345679e-10)";
#endif
	check_text_round_trip(Vector2(1.2, 3.4), "Vector2(1.2, 3.4)", true);
	check_text_round_trip(Vector2(-0.75, 6.25), "Vector2(-0.75, 6.25)", true);
	check_text_round_trip(Vector2(1.234567898765432123456789e30, 1.234567898765432123456789e-10), extreme_text, true);
}

struct TextRow {
	const char *label;
	Variant value;
	const char *text;
};

TEST_CASE("[Variant] Small values are written the same with and without pretty printing") {
	const PackedByteArray bytes = { 79, 114, 98, 108, 105, 116, 33 };
	const PackedInt32Array numbers = { 17, -2, 300000 };
	const TextRow rows[] = {
		{ "empty array", Array(), "[]" },
		{ "empty dictionary", Dictionary(), "{}" },
		{ "one-item array", Array({ 4242 }), "[4242]" },
		{ "one-entry dictionary", Dictionary({ { 321, String("four five six") } }), "{\n321: \"four five six\"\n}" },
		{ "flag entry", Dictionary({ { "flag", true } }), "{\n\"flag\": true\n}" },
		{ "Transform2D", Transform2D(0.5f, 1.5f, 2.5f, 3.5f, 4.5f, 5.5f), "Transform2D(0.5, 1.5, 2.5, 3.5, 4.5, 5.5)" },
		{ "Transform3D", Transform3D(0.5f, 1.5f, 2.5f, 3.5f, 4.5f, 5.5f, 6.5f, 7.5f, 8.5f, 9.5f, 10.5f, 11.5f), "Transform3D(0.5, 1.5, 2.5, 3.5, 4.5, 5.5, 6.5, 7.5, 8.5, 9.5, 10.5, 11.5)" },
		{ "Vector3", Vector3(4, 5, 6), "Vector3(4, 5, 6)" },
		{ "bytes", bytes, "PackedByteArray(79, 114, 98, 108, 105, 116, 33)" },
		{ "int32 numbers", numbers, "PackedInt32Array(17, -2, 300000)" },
	};

	for (const TextRow &row : rows) {
		INFO("Row: ", row.label);
		check_text_round_trip(row.value, row.text, true);
		check_text_round_trip(row.value, row.text, false);
	}
}

static Array count_up(int in_first, int in_count) {
	Array result;
	for (int i = 0; i < in_count; i++) {
		result.push_back(in_first + i);
	}
	return result;
}

TEST_CASE("[Variant] Pretty printing puts each container entry on its own line") {
	const Dictionary arrays_by_id = { { 1, count_up(5, 20) }, { 2, Array({ 40, 41, 42, 42, 43, 45 }) } };
	const Array dictionaries_in_array = {
		Dictionary({ { 3, String("X") }, { 4, String("Y") } }),
		Dictionary({ { 5, Array({ 1, 11, 111 }) } }),
	};
	// Keys are sorted as text, so a StringName key sits between the String keys and gets its & prefix.
	const Dictionary mixed_keys = { { StringName("C"), 3 }, { "A", 1 }, { StringName("B"), 2 }, { "D", 4 } };

	const TextRow rows[] = {
		{ "arrays by id", arrays_by_id, "{\n1: [5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24],\n2: [40, 41, 42, 42, 43, 45]\n}" },
		{ "dictionaries in array", dictionaries_in_array, "[{\n3: \"X\",\n4: \"Y\"\n}, {\n5: [1, 11, 111]\n}]" },
		{ "mixed keys", mixed_keys, "{\n\"A\": 1,\n&\"B\": 2,\n&\"C\": 3,\n\"D\": 4\n}" },
	};
	for (const TextRow &row : rows) {
		INFO("Row: ", row.label);
		check_text_round_trip(row.value, row.text, true);
	}
}

TEST_CASE("[Variant] Nested arrays are written inline and parse back") {
	const Array nested = { 7, String("seven"), Array({ Variant(), true }) };
	check_text_round_trip(nested, "[7, \"seven\", [null, true]]", true);
}

TEST_CASE("[Variant] A dictionary written without pretty printing parses back") {
	// The table is { {7: 8}: 9, 2: "hi", 3: {null: []} }. Entries come out sorted by key.
	const Dictionary table = { { Dictionary({ { 7, 8 } }), 9 }, { 2, String("hi") }, { 3, Dictionary({ { Variant(), Array() } }) } };
	check_text_round_trip(table, "{\n2: \"hi\",\n3: {\nnull: []\n},\n{\n7: 8\n}: 9\n}", false);
}

// A cycle has no text. The writer has to give up at its depth limit and must not overflow the stack.
static void check_writer_survives(const Variant &in_cyclic_container) {
	String ignored_text;
	MUTE_ERROR_PRINTING;
	VariantWriter::write_to_string(in_cyclic_container, ignored_text);
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Variant] The writer survives arrays that contain themselves") {
	Array holds_itself;
	holds_itself.push_back(holds_itself);
	check_writer_survives(holds_itself);

	Array first;
	Array second;
	first.push_back(second);
	second.push_back(first);
	check_writer_survives(first);

	// The cycles are broken again, otherwise the arrays leak when the test ends.
	holds_itself.clear();
	first.clear();
	second.clear();
}

TEST_CASE("[Variant] The writer survives dictionaries that contain themselves") {
	Dictionary holds_itself;
	holds_itself[1] = holds_itself;
	check_writer_survives(holds_itself);

	Dictionary first;
	Dictionary second;
	first[2] = second;
	second[1] = first;
	check_writer_survives(first);

	holds_itself.clear();
	first.clear();
	second.clear();
}

// A dictionary that is its own key is left untested, since writing it is still broken.

TEST_CASE("[Variant] Objects are written with line breaks that follow the pretty flag") {
	Object lone;
	const Variant lone_value = &lone;
	CHECK(write_text(lone_value, false) == "Object(Object,\"script\":null)\n");
	CHECK(write_text(lone_value, true) == "Object(Object,\n\"script\": null\n)");

	// Inside a dictionary the object keeps its own line breaks, so a compact write ends with an empty line.
	const Dictionary holder = { { 5, lone_value } };
	CHECK(write_text(holder, true) == "{\n5: Object(Object,\n\"script\": null\n)\n}");
	CHECK(write_text(holder, false) == "{\n5: Object(Object,\"script\":null)\n\n}");
}

TEST_CASE("[Variant] Objects stored as metadata are written inside their owner") {
	Object outer;
	Object middle;
	Object inner;
	outer.set_meta("child", &middle);
	middle.set_meta("grandchild", &inner);
	const Variant outer_value = &outer;

	const String compact_text = "Object(Object,\"script\":null,\"metadata/child\":"
								"Object(Object,\"script\":null,\"metadata/grandchild\":"
								"Object(Object,\"script\":null)\n)\n)\n";
	const String pretty_text = "Object(Object,\n"
							   "\"script\": null,\n"
							   "\"metadata/child\": Object(Object,\n"
							   "\"script\": null,\n"
							   "\"metadata/grandchild\": Object(Object,\n"
							   "\"script\": null\n"
							   ")\n)\n)";
	CHECK(write_text(outer_value, false) == compact_text);
	CHECK(write_text(outer_value, true) == pretty_text);
}

TEST_CASE("[Variant] Equal values compare equal and different values do not") {
	check_equality<Variant>(7, 7, 8);
	check_equality<Variant>(String("left"), String("left"), String("right"));
	check_equality<Variant>(Vector2(1, 2), Vector2(1, 2), Vector2(2, 1));

	// An empty value of any type is still not nil.
	const Variant empty_values[] = { Variant(0), Variant(String()), Variant(Array()), Variant(Dictionary()) };
	for (const Variant &empty_value : empty_values) {
		CHECK(empty_value != Variant());
		CHECK_FALSE(empty_value == Variant());
	}
}

// A value type matches itself, matches an equal copy built separately and rejects a different value.
static void check_identity_by_value(const Variant &in_value, const Variant &in_equal_copy, const Variant &in_different, int in_test_line) {
	INFO("identity checks at test line " << in_test_line);
	CHECK(in_value.identity_compare(in_value));
	CHECK(in_value.identity_compare(in_equal_copy));
	CHECK_FALSE(in_value.identity_compare(in_different));
}

// A reference type matches only itself, so a fresh empty one of the same type is different.
static void check_identity_by_reference(const Variant &in_value, const Variant &in_fresh, int in_test_line) {
	INFO("identity checks at test line " << in_test_line);
	CHECK(in_value.identity_compare(in_value));
	CHECK_FALSE(in_value.identity_compare(in_fresh));
}

#define CHECK_IDENTITY_COMPARE(m_value, m_equal_copy, m_different) check_identity_by_value(m_value, m_equal_copy, m_different, __LINE__)
#define CHECK_IDENTITY_BY_REFERENCE(m_value, m_fresh) check_identity_by_reference(m_value, m_fresh, __LINE__)

TEST_CASE("[Variant] Identity comparison") {
	// Value types are compared by value
	CHECK_IDENTITY_COMPARE(AABB(), AABB(), AABB(Vector3(1, 2, 3), Vector3(1, 2, 3)));
	CHECK_IDENTITY_COMPARE(Basis(), Basis(), Basis(Quaternion(Vector3(1, 2, 3).normalized(), 45)));
	CHECK_IDENTITY_COMPARE(true, true, false);
	CHECK_IDENTITY_COMPARE(Callable(), Callable(), Callable(ObjectID(), StringName("lambda")));
	CHECK_IDENTITY_COMPARE(Color(), Color(), Color(255, 0, 255));
	CHECK_IDENTITY_COMPARE(1.0, 1.0, 2.0);
	CHECK_IDENTITY_COMPARE(1, 1, 2);
	CHECK_IDENTITY_COMPARE(Variant(), Variant(), true);
	CHECK_IDENTITY_COMPARE(EntityPath("orblit"), EntityPath("orblit"), EntityPath("waiting"));
	CHECK_IDENTITY_COMPARE(Plane(), Plane(), Plane(Vector3(1, 2, 3), 42));
	CHECK_IDENTITY_COMPARE(Projection(), Projection(), Projection(Transform3D(Basis(Vector3(1, 2, 3).normalized(), 45), Vector3(1, 2, 3))));
	CHECK_IDENTITY_COMPARE(Quaternion(), Quaternion(), Quaternion(Vector3(1, 2, 3).normalized(), 45));
	CHECK_IDENTITY_COMPARE(Rect2(), Rect2(), Rect2(Point2(Vector2(1, 2)), Size2(Vector2(1, 2))));
	CHECK_IDENTITY_COMPARE(Rect2i(), Rect2i(), Rect2i(Point2i(Vector2i(1, 2)), Size2i(Vector2i(1, 2))));
	CHECK_IDENTITY_COMPARE(RID(), RID(), RID::from_uint64(123));
	CHECK_IDENTITY_COMPARE(Signal(), Signal(), Signal(ObjectID(), StringName("lambda")));
	CHECK_IDENTITY_COMPARE("orblit", "orblit", "waiting");
	CHECK_IDENTITY_COMPARE(StringName("orblit"), StringName("orblit"), StringName("waiting"));
	CHECK_IDENTITY_COMPARE(Transform2D(), Transform2D(), Transform2D(45, Vector2(1, 2)));
	CHECK_IDENTITY_COMPARE(Transform3D(), Transform3D(), Transform3D(Basis(Quaternion(Vector3(1, 2, 3).normalized(), 45)), Vector3(1, 2, 3)));
	CHECK_IDENTITY_COMPARE(Vector2(), Vector2(), Vector2(1, 2));
	CHECK_IDENTITY_COMPARE(Vector2i(), Vector2i(), Vector2i(1, 2));
	CHECK_IDENTITY_COMPARE(Vector3(), Vector3(), Vector3(1, 2, 3));
	CHECK_IDENTITY_COMPARE(Vector3i(), Vector3i(), Vector3i(1, 2, 3));
	CHECK_IDENTITY_COMPARE(Vector4(), Vector4(), Vector4(1, 2, 3, 4));
	CHECK_IDENTITY_COMPARE(Vector4i(), Vector4i(), Vector4i(1, 2, 3, 4));

	// Reference types are compared by reference
	CHECK_IDENTITY_BY_REFERENCE(Array(), Array());
	CHECK_IDENTITY_BY_REFERENCE(Dictionary(), Dictionary());
	CHECK_IDENTITY_BY_REFERENCE(PackedByteArray(), PackedByteArray());
	CHECK_IDENTITY_BY_REFERENCE(PackedColorArray(), PackedColorArray());
	CHECK_IDENTITY_BY_REFERENCE(PackedVector4Array(), PackedVector4Array());
	CHECK_IDENTITY_BY_REFERENCE(PackedFloat32Array(), PackedFloat32Array());
	CHECK_IDENTITY_BY_REFERENCE(PackedFloat64Array(), PackedFloat64Array());
	CHECK_IDENTITY_BY_REFERENCE(PackedInt32Array(), PackedInt32Array());
	CHECK_IDENTITY_BY_REFERENCE(PackedInt64Array(), PackedInt64Array());
	CHECK_IDENTITY_BY_REFERENCE(PackedStringArray(), PackedStringArray());
	CHECK_IDENTITY_BY_REFERENCE(PackedVector2Array(), PackedVector2Array());
	CHECK_IDENTITY_BY_REFERENCE(PackedVector3Array(), PackedVector3Array());

	// Objects are compared by their id, so two live objects differ and the same one matches itself.
	Object first_object;
	Object second_object;
	const Variant first_value = &first_object;
	const Variant second_value = &second_object;
	CHECK_IDENTITY_BY_REFERENCE(first_value, second_value);

	// Two null objects are the same, and a null object is not a live one.
	CHECK_IDENTITY_COMPARE(Variant(static_cast<Object *>(nullptr)), Variant(static_cast<Object *>(nullptr)), first_value);

	// A freed object keeps its old id, which never matches the id of another freed object.
	Object *first_freed = heap_new(Object);
	Object *second_freed = heap_new(Object);
	const Variant first_freed_value = first_freed;
	const Variant second_freed_value = second_freed;
	heap_delete(first_freed);
	heap_delete(second_freed);
	CHECK_FALSE(first_freed_value.identity_compare(second_freed_value));
}

static Dictionary dictionary_in_dictionary(int in_key_payload, int in_value_payload) {
	Dictionary key_part;
	key_part[8] = in_key_payload;
	Dictionary value_part;
	value_part[10] = in_value_payload;
	Dictionary result;
	result[key_part] = value_part;
	return result;
}

TEST_CASE("[Variant] Containers inside containers compare by content") {
	const Array nested_array = { 5, { 6, 7 } };
	const Array array_copy = { 5, { 6, 7 } };
	const Array array_with_other_item = { 5, { 6, 8 } };
	check_equality<Variant>(nested_array, nested_array, array_with_other_item);
	check_equality<Variant>(nested_array, array_copy, array_with_other_item);

	const Variant base = dictionary_in_dictionary(9, 11);
	const Variant equivalents[] = { base, dictionary_in_dictionary(9, 11) };
	const Variant others[] = { dictionary_in_dictionary(0, 11), dictionary_in_dictionary(9, 0) };
	for (const Variant &equivalent : equivalents) {
		for (const Variant &other : others) {
			check_equality(base, equivalent, other);
		}
	}
}

TEST_CASE("[Variant] Every utility function argument has a name") {
	List<StringName> function_names;
	Variant::get_utility_function_list(&function_names);

	for (const StringName &function_name : function_names) {
		if (Variant::is_utility_function_vararg(function_name)) {
			continue;
		}
		const int argument_count = Variant::get_utility_function_argument_count(function_name);
		for (int position = 0; position < argument_count; position++) {
			const String argument_name = Variant::get_utility_function_argument_name(function_name, position);
			const bool is_unnamed = argument_name.is_empty() || argument_name.begins_with("_unnamed_arg");
			CHECK_FALSE_MESSAGE(is_unnamed, vformat("Unnamed argument in position %d of function '%s'.", position, function_name));
		}
	}
}

TEST_CASE("[Variant] The not operator agrees with booleanize for every type") {
	for (int type_index = 0; type_index < Variant::VARIANT_MAX; type_index++) {
		INFO("Variant type ", type_index);
		Variant value;
		Callable::CallError call_error;
		Variant::construct(Variant::Type(type_index), value, nullptr, 0, call_error);
		CHECK(call_error.error == Callable::CallError::CALL_OK);

		const Variant negated = Variant::evaluate(Variant::OP_NOT, value, Variant());
		CHECK(negated.get_type() == Variant::BOOL);
		CHECK(bool(negated) == !value.booleanize());
	}
}

TEST_CASE("[Variant] A big integer vector keeps its value when made 2D") {
	const Vector3i three(16777217, -16777219, 5);
	const Vector4i four(16777219, -16777221, 16777223, 8);
	CHECK(Variant(three).operator Vector2i() == Vector2i(16777217, -16777219));
	CHECK(Variant(four).operator Vector2i() == Vector2i(16777219, -16777221));
}

TEST_CASE("[Variant] Points left over make no face") {
	const PackedVector3Array two = { Vector3(1, 2, 3), Vector3(4, 5, 6) };
	CHECK(Variant(two).operator Vector<Face3>().is_empty());

	const PackedVector3Array four = { Vector3(), Vector3(1, 0, 0), Vector3(0, 1, 0), Vector3(0, 0, 1) };
	const Vector<Face3> faces = Variant(four).operator Vector<Face3>();
	REQUIRE(faces.size() == 1);
	CHECK(faces[0].vertex[2] == Vector3(0, 1, 0));
}

} // namespace TestVariant

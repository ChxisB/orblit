/**************************************************************************/
/*  test_debug_adapter_variables.cpp                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_debug_adapter_variables)

#ifdef TOOLS_ENABLED

#include "editor/debugger/debug_adapter/debug_adapter_variables.h"

namespace TestDebugAdapterVariables {

using DebugAdapterVariables::Row;

TEST_CASE("[Editor] Debug adapter rows of a value made of numbers") {
	const Vector<Row> rows = DebugAdapterVariables::list_rows(Vector2i(3, -4));
	REQUIRE(rows.size() == 2);
	CHECK(rows[0].name == "x");
	CHECK(rows[0].type == "int");
	// Whole numbers print like fractions. Clients have always seen them this way.
	CHECK(rows[0].text == rtos(3));
	CHECK(rows[1].text == rtos(-4));
	CHECK(rows[1].child.get_type() == Variant::NIL);
}

TEST_CASE("[Editor] Debug adapter rows of a value made of other values") {
	const Vector<Row> rows = DebugAdapterVariables::list_rows(Plane(Vector3(0, 1, 0), 2.0));
	REQUIRE(rows.size() == 2);
	CHECK(rows[0].name == "d");
	CHECK(rows[0].child.get_type() == Variant::NIL);
	CHECK(rows[1].name == "normal");
	CHECK(rows[1].type == "Vector3");
	CHECK(Vector3(rows[1].child) == Vector3(0, 1, 0));
}

TEST_CASE("[Editor] Debug adapter rows of lists and dictionaries") {
	const PackedFloat32Array floats = { 1.0f };
	const Vector<Row> packed = DebugAdapterVariables::list_rows(floats);
	REQUIRE(packed.size() == 2);
	CHECK(packed[0].name == "size");
	CHECK(packed[0].text == "1");
	CHECK(packed[1].type == "float");
	CHECK(packed[1].text == rtos(1.0));

	const Vector<Row> loose = DebugAdapterVariables::list_rows(Array({ 1.0 }));
	REQUIRE(loose.size() == 2);
	CHECK(loose[1].type == "float");
	CHECK(loose[1].text == Variant(1.0).operator String());

	Dictionary dictionary;
	dictionary["key"] = 7;
	const Vector<Row> entries = DebugAdapterVariables::list_rows(dictionary);
	REQUIRE(entries.size() == 1);
	CHECK(entries[0].name == "key");
	CHECK(entries[0].text == "7");
}

TEST_CASE("[Editor] Debug adapter values that open into rows") {
	CHECK(DebugAdapterVariables::has_rows(Variant::DICTIONARY));
	CHECK(DebugAdapterVariables::has_rows(Variant::PACKED_VECTOR4_ARRAY));
	CHECK_FALSE(DebugAdapterVariables::has_rows(Variant::STRING));
	CHECK_FALSE(DebugAdapterVariables::has_rows(Variant::VECTOR4));
	CHECK_FALSE(DebugAdapterVariables::has_rows(Variant::PROJECTION));
	CHECK_FALSE(DebugAdapterVariables::has_rows(Variant::OBJECT));
}

} // namespace TestDebugAdapterVariables

#endif // TOOLS_ENABLED

/**************************************************************************/
/*  test_grid_map_editor_rules.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_grid_map_editor_rules)

#ifdef TOOLS_ENABLED

#include "modules/world/gridmap/editor/grid_map_editor_rules.h"

namespace TestGridMapEditorRules {

using namespace GridMapEditorRules;

TEST_CASE("[Editor][GridMapEditorRules] A dragged box has its lower corner first") {
	const Box box = get_ordered_box(Vector3(4, 1, -2), Vector3(1, 3, -5));
	CHECK(box.begin == Vector3(1, 1, -5));
	CHECK(box.end == Vector3(4, 3, -2));

	const Box same = get_ordered_box(Vector3(2, 2, 2), Vector3(2, 2, 2));
	CHECK(same.begin == same.end);
}

TEST_CASE("[Editor][GridMapEditorRules] A box lists its cells with x slowest and the corners included") {
	const LocalVector<Vector3i> cells = get_box_cells({ Vector3(0, 0, 0), Vector3(1, 0, 2) });
	REQUIRE(cells.size() == 6);
	CHECK(cells[0] == Vector3i(0, 0, 0));
	CHECK(cells[2] == Vector3i(0, 0, 2));
	CHECK(cells[3] == Vector3i(1, 0, 0));
	CHECK(cells[5] == Vector3i(1, 0, 2));

	// Corners are cut to whole cells, as the selection of a half cell never grows.
	CHECK(get_box_cells({ Vector3(0.9, 0, 0), Vector3(1.9, 0, 0) }).size() == 2);
	CHECK(get_box_cells({ Vector3(3, 0, 0), Vector3(2, 0, 0) }).size() == 0);
}

TEST_CASE("[Editor][GridMapEditorRules] The facing axis follows the view direction") {
	const Basis plain;
	CHECK(get_facing_axis(plain, Vector3::UP) == Vector3::AXIS_Y);
	CHECK(get_facing_axis(plain, Vector3::LEFT) == Vector3::AXIS_X);
	CHECK(get_facing_axis(plain, Vector3::FORWARD) == Vector3::AXIS_Z);

	// A quarter turn about X lets the grid's Z axis point up.
	const Basis turned(Vector3(1, 0, 0), Math::PI / 2);
	CHECK(get_facing_axis(turned, Vector3::UP) == Vector3::AXIS_Z);

	// Ties go to Z first and then to Y.
	CHECK(get_facing_axis(plain, Vector3(1, 1, 1)) == Vector3::AXIS_Z);
	CHECK(get_facing_axis(plain, Vector3(1, 1, 0)) == Vector3::AXIS_Y);
}

TEST_CASE("[Editor][GridMapEditorRules] A turn axis points along the axis, backward when asked") {
	CHECK(get_turn_axis(Vector3::AXIS_X, false) == Vector3(1, 0, 0));
	CHECK(get_turn_axis(Vector3::AXIS_Y, true) == Vector3(0, -1, 0));
	CHECK(get_turn_axis(Vector3::AXIS_Z, false) == Vector3(0, 0, 1));
}

TEST_CASE("[Editor][GridMapEditorRules] A stroke fills the cells between two cursor cells on the floor") {
	const int floor_levels[3] = { 7, 3, 9 };

	// Axis Y walks X and Z, and the floor of Y is used whatever the ends say.
	LocalVector<Vector3i> line = get_stroke_cells(Vector3i(0, 0, 0), Vector3i(3, 5, 0), Vector3::AXIS_Y, floor_levels);
	REQUIRE(line.size() == 4);
	for (uint32_t i = 0; i < line.size(); i++) {
		CHECK(line[i] == Vector3i(i, 3, 0));
	}

	// Axis X walks Y and Z.
	line = get_stroke_cells(Vector3i(0, 1, 1), Vector3i(0, 1, 3), Vector3::AXIS_X, floor_levels);
	REQUIRE(line.size() == 3);
	CHECK(line[0] == Vector3i(7, 1, 1));
	CHECK(line[2] == Vector3i(7, 1, 3));

	// Axis Z walks X and Y.
	line = get_stroke_cells(Vector3i(2, 2, 0), Vector3i(2, 2, 0), Vector3::AXIS_Z, floor_levels);
	REQUIRE(line.size() == 1);
	CHECK(line[0] == Vector3i(2, 2, 9));
}

TEST_CASE("[Editor][GridMapEditorRules] A scroll adds up until it is worth a floor") {
	FloorScroll scroll = add_floor_scroll(0.0, 0.6);
	CHECK(scroll.step == 0);
	CHECK(scroll.rest == doctest::Approx(0.6));

	scroll = add_floor_scroll(scroll.rest, 0.6);
	CHECK(scroll.step == 1);
	CHECK(scroll.rest == doctest::Approx(0.2));

	scroll = add_floor_scroll(-0.6, -0.6);
	CHECK(scroll.step == -1);
	CHECK(scroll.rest == doctest::Approx(-0.2));

	// Exactly one is not enough.
	CHECK(add_floor_scroll(0.5, 0.5).step == 0);
}

TEST_CASE("[Editor][GridMapEditorRules] A pasted box follows the turn of the clipboard") {
	const Box straight = get_pasted_box(Basis(), Vector3(2, 0, 1), Vector3(1, 1, 1));
	CHECK(straight.begin == Vector3(1, 1, 1));
	CHECK(straight.end == Vector3(3, 1, 2));

	// A quarter turn about Y sends the size (2, 0, 1) to (1, 0, -2), and the corners are put in order again.
	const Box turned = get_pasted_box(Basis(Vector3(0, 1, 0), Math::PI / 2), Vector3(2, 0, 1), Vector3(1, 1, 1));
	CHECK(turned.begin.is_equal_approx(Vector3(1, 1, -1)));
	CHECK(turned.end.is_equal_approx(Vector3(2, 1, 1)));
}

TEST_CASE("[Editor][GridMapEditorRules] A search matches the name in any case and the category as typed") {
	CHECK(matches_search("Stone Wall", "walls", ""));
	CHECK(matches_search("Stone Wall", "walls", "stone"));
	CHECK(matches_search("Stone Wall", "walls", "wall"));
	CHECK_FALSE(matches_search("Stone Wall", "", "wood"));
	// The name is lowered, and the category is not.
	CHECK(matches_search("Door", "props/doors", "doors"));
	CHECK_FALSE(matches_search("Door", "props/Doors", "doors"));
}

TEST_CASE("[Editor][GridMapEditorRules] A picked palette item stays in range") {
	CHECK(clamp_palette_item(-7, 5) == -1);
	CHECK(clamp_palette_item(-1, 5) == -1);
	CHECK(clamp_palette_item(3, 5) == 3);
	CHECK(clamp_palette_item(5, 5) == 4);
	CHECK(clamp_palette_item(2, 0) == -1);
}

TEST_CASE("[Editor][GridMapEditorRules] The cursor text names the cell, and the selection when there is one") {
	const Vector3i cursor(1, -2, 3);
	CHECK(get_cursor_text(cursor, false, { Vector3(), Vector3() }) == "(1, -2, 3)");

	const String single = get_cursor_text(cursor, true, { Vector3(4, 5, 6), Vector3(4, 5, 6) });
	CHECK(single == String::utf8(u8"(1, -2, 3)  \u2317  (4, 5, 6)"));

	const String range = get_cursor_text(cursor, true, { Vector3(4, 5, 6), Vector3(7, 8, 9) });
	CHECK(range == String::utf8(u8"(1, -2, 3)  \u2317  (4, 5, 6) \u2192 (7, 8, 9)"));
}

TEST_CASE("[Editor][GridMapEditorRules] Category paths make a tree with every prefix as a node") {
	LocalVector<CategoryItem> listed;
	const char *categories[] = { "walls/stone", "walls/wood", "floor", "", "walls/stone/old" };
	for (int i = 0; i < 5; i++) {
		CategoryItem item;
		item.id = i;
		item.category = categories[i];
		listed.push_back(item);
	}
	const CategoryMap map = build_category_map(listed);

	REQUIRE(map.roots.size() == 2);
	CHECK(map.roots[0] == StringName("walls"));
	CHECK(map.roots[1] == StringName("floor"));

	CHECK(map.items["walls"].size() == 3);
	CHECK(map.items["walls/stone"].size() == 2);
	CHECK(map.items["walls/stone/old"].has(4));
	CHECK(map.items["floor"].has(2));
	// An item without a category is in no node.
	for (const KeyValue<StringName, HashSet<int>> &entry : map.items) {
		CHECK_FALSE(entry.value.has(3));
	}

	const HashSet<StringName> &under_walls = map.children["walls"];
	CHECK(under_walls.size() == 2);
	CHECK(under_walls.has("walls/stone"));
	CHECK(under_walls.has("walls/wood"));
	// A leaf has an empty entry, so that the lookup of its children finds it.
	CHECK(map.children.has("walls/wood"));
	CHECK(map.children["walls/wood"].size() == 0);
	CHECK(map.children["walls/stone"].has("walls/stone/old"));
	CHECK(map.children[""].size() == 2);
}

TEST_CASE("[Editor][GridMapEditorRules] The cube geometry has the faces, the edges and one outline per axis") {
	const CubeGeometry cube = get_cube_geometry();
	CHECK(cube.triangles.size() == 36);
	CHECK(cube.lines.size() == 24);
	for (int axis = 0; axis < 3; axis++) {
		CHECK(cube.plane_outlines[axis].size() == 16);
	}

	// The first face is the +X side, and its first triangle starts at the far corner.
	CHECK(cube.triangles[0] == Vector3(1, 1, 1));
	CHECK(cube.triangles[1] == Vector3(1, 1, 0));
	CHECK(cube.triangles[2] == Vector3(1, 0, 0));

	for (const Vector3 &corner : cube.triangles) {
		for (int axis = 0; axis < 3; axis++) {
			CHECK((corner[axis] == 0 || corner[axis] == 1));
		}
	}

	// An outline is a thin strip around the middle plane of its axis, so it is flat to within 0.01.
	for (int axis = 0; axis < 3; axis++) {
		for (const Vector3 &point : cube.plane_outlines[axis]) {
			CHECK(Math::abs(point[axis]) <= doctest::Approx(0.01));
		}
	}
}

} //namespace TestGridMapEditorRules

#endif // TOOLS_ENABLED

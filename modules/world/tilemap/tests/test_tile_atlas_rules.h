/**************************************************************************/
/*  test_tile_atlas_rules.h                                               */

#pragma once

#include "tests/test_macros.h"

#ifdef TOOLS_ENABLED

#include "../editor/tile_atlas_rules.h"

namespace TestTileAtlasRules {

using namespace TileAtlasRules;

TEST_CASE("[TileAtlasRules] Handles alternate between corners and edges clockwise") {
	for (int slot = 0; slot < 4; slot++) {
		CHECK(corner_handle(slot) == slot * 2);
		CHECK(edge_handle(slot) == slot * 2 + 1);
	}
	CHECK(sides_moved_by(corner_handle(0)) == (LEFT_BIT | TOP_BIT));
	CHECK(sides_moved_by(edge_handle(0)) == TOP_BIT);
	CHECK(sides_moved_by(corner_handle(1)) == (TOP_BIT | RIGHT_BIT));
	CHECK(sides_moved_by(edge_handle(1)) == RIGHT_BIT);
	CHECK(sides_moved_by(corner_handle(2)) == (RIGHT_BIT | BOTTOM_BIT));
	CHECK(sides_moved_by(edge_handle(2)) == BOTTOM_BIT);
	CHECK(sides_moved_by(corner_handle(3)) == (BOTTOM_BIT | LEFT_BIT));
	CHECK(sides_moved_by(edge_handle(3)) == LEFT_BIT);
	CHECK(sides_moved_by(NO_HANDLE) == 0);
	CHECK(sides_moved_by(HANDLE_COUNT) == 0);
}

TEST_CASE("[TileAtlasRules] Each handle gets the cursor that points along its drag") {
	CHECK(cursor_for_handle(corner_handle(0)) == HandleCursor::DIAGONAL_FORWARD);
	CHECK(cursor_for_handle(corner_handle(2)) == HandleCursor::DIAGONAL_FORWARD);
	CHECK(cursor_for_handle(corner_handle(1)) == HandleCursor::DIAGONAL_BACK);
	CHECK(cursor_for_handle(corner_handle(3)) == HandleCursor::DIAGONAL_BACK);
	CHECK(cursor_for_handle(edge_handle(0)) == HandleCursor::VERTICAL);
	CHECK(cursor_for_handle(edge_handle(2)) == HandleCursor::VERTICAL);
	CHECK(cursor_for_handle(edge_handle(1)) == HandleCursor::HORIZONTAL);
	CHECK(cursor_for_handle(edge_handle(3)) == HandleCursor::HORIZONTAL);
}

TEST_CASE("[TileAtlasRules] A slot grows into a free neighbor or when the tile can shrink the other way") {
	CHECK(growth_direction(0) == Vector2i(0, -1));
	CHECK(growth_direction(1) == Vector2i(1, 0));
	CHECK(growth_direction(2) == Vector2i(0, 1));
	CHECK(growth_direction(3) == Vector2i(-1, 0));

	CHECK(can_grow_toward(0, true, Vector2i(1, 1)));
	CHECK_FALSE(can_grow_toward(0, false, Vector2i(1, 1)));
	// Up and down look at the height, left and right at the width.
	CHECK(can_grow_toward(0, false, Vector2i(1, 2)));
	CHECK_FALSE(can_grow_toward(0, false, Vector2i(2, 1)));
	CHECK(can_grow_toward(3, false, Vector2i(2, 1)));
	CHECK_FALSE(can_grow_toward(3, false, Vector2i(1, 2)));
}

TEST_CASE("[TileAtlasRules] The handle layout puts handles on the corners and edge middles of the grown frame") {
	const bool all_free[4] = { true, true, true, true };
	const HandleLayout layout = HandleLayout::around(Rect2(10, 20, 30, 40), Size2(4, 4), all_free);

	CHECK(layout.frame == Rect2(6, 16, 34, 44));
	CHECK(layout.corner_rect(0) == Rect2(6, 16, 4, 4));
	CHECK(layout.corner_rect(1) == Rect2(40, 16, 4, 4));
	CHECK(layout.corner_rect(2) == Rect2(40, 60, 4, 4));
	CHECK(layout.corner_rect(3) == Rect2(6, 60, 4, 4));
	CHECK(layout.edge_rect(0) == Rect2(23, 16, 4, 4));
	CHECK(layout.edge_rect(3) == Rect2(6, 38, 4, 4));

	CHECK(layout.pick(Point2(7, 17)) == corner_handle(0));
	CHECK(layout.pick(Point2(24, 17)) == edge_handle(0));
	CHECK(layout.pick(Point2(41, 61)) == corner_handle(2));
	CHECK(layout.pick(Point2(25, 40)) == NO_HANDLE);
}

TEST_CASE("[TileAtlasRules] A corner needs both of its slots and an edge only its own") {
	const bool left_blocked[4] = { true, true, true, false };
	const HandleLayout layout = HandleLayout::around(Rect2(0, 0, 10, 10), Size2(2, 2), left_blocked);

	CHECK(layout.edge_usable(0));
	CHECK_FALSE(layout.edge_usable(3));
	CHECK_FALSE(layout.corner_usable(0));
	CHECK(layout.corner_usable(1));
	CHECK_FALSE(layout.corner_usable(3));
	// The top left corner sits at (-2, -2) and cannot be picked while the left side is blocked.
	CHECK(layout.pick(Point2(-1, -1)) == NO_HANDLE);
	CHECK(layout.pick(Point2(11, -1)) == corner_handle(1));
}

TEST_CASE("[TileAtlasRules] When two handles overlap the later one in clockwise order wins") {
	const bool all_free[4] = { true, true, true, true };
	const HandleLayout layout = HandleLayout::around(Rect2(0, 0, 10, 10), Size2(30, 30), all_free);

	CHECK(layout.corner_rect(0).has_point(Point2(-5, -20)));
	CHECK(layout.edge_rect(0).has_point(Point2(-5, -20)));
	CHECK(layout.pick(Point2(-5, -20)) == edge_handle(0));
}

TEST_CASE("[TileAtlasRules] Resizing moves only the sides the handle owns") {
	const Rect2i old_tile(2, 3, 4, 5);
	Vector<Vector2i> asked;
	const auto reach = [&asked](const Vector2i &in_direction) {
		asked.push_back(in_direction);
		return Vector2i(in_direction.x * 8, in_direction.y * 8);
	};

	// The pointer reaches (-8, 0) to the left and (0, -8) upward.
	CHECK(resized_tile(old_tile, corner_handle(0), reach) == Rect2i(-7, -7, 13, 15));
	CHECK(asked.size() == 2);
	CHECK(asked[0] == Vector2i(-1, 0));
	CHECK(asked[1] == Vector2i(0, -1));

	asked.clear();
	CHECK(resized_tile(old_tile, edge_handle(1), reach) == Rect2i(2, 3, 6, 5));
	CHECK(asked.size() == 1);
	CHECK(asked[0] == Vector2i(1, 0));

	asked.clear();
	CHECK(resized_tile(old_tile, edge_handle(2), reach) == Rect2i(2, 3, 4, 5));
	CHECK(asked.size() == 1);
	CHECK(asked[0] == Vector2i(0, 1));
}

TEST_CASE("[TileAtlasRules] A resized tile keeps at least one cell and never flips over") {
	const Rect2i old_tile(2, 3, 4, 5);
	const auto far_past = [](const Vector2i &in_direction) {
		return Vector2i(in_direction.x * 100, in_direction.y * 100);
	};
	// Dragging the left edge to the right of the tile stops at the last column.
	const auto drag_left_edge_far_right = [](const Vector2i &) { return Vector2i(50, 0); };
	CHECK(resized_tile(old_tile, edge_handle(3), drag_left_edge_far_right) == Rect2i(5, 3, 1, 5));

	// Dragging the right edge to the left of the tile stops one cell right of the tile start.
	const auto drag_right_edge_far_left = [](const Vector2i &) { return Vector2i(-50, 0); };
	CHECK(resized_tile(old_tile, edge_handle(1), drag_right_edge_far_left) == Rect2i(2, 3, 1, 5));

	CHECK(resized_tile(old_tile, corner_handle(2), far_past) == Rect2i(2, 3, 98, 97));
}

TEST_CASE("[TileAtlasRules] Spans run from corner to corner whichever way the drag went") {
	CHECK(spanned_cells(Vector2i(1, 2), Vector2i(3, 5)) == Rect2i(1, 2, 3, 4));
	CHECK(spanned_cells(Vector2i(3, 5), Vector2i(1, 2)) == Rect2i(1, 2, 3, 4));
	CHECK(spanned_cells(Vector2i(4, 4), Vector2i(4, 4)) == Rect2i(4, 4, 1, 1));
}

TEST_CASE("[TileAtlasRules] A dragged area stops at the edge of the grid") {
	CHECK(dragged_area(Vector2i(3, 5), Vector2i(1, 2), Vector2i(10, 10)) == Rect2i(1, 2, 3, 4));
	CHECK(dragged_area(Vector2i(3, 5), Vector2i(1, 2), Vector2i(3, 4)) == Rect2i(1, 2, 2, 2));
	CHECK(dragged_area(Vector2i(0, 0), Vector2i(0, 0), Vector2i(5, 5)) == Rect2i(0, 0, 1, 1));
}

TEST_CASE("[TileAtlasRules] Cells are clamped into the grid") {
	CHECK(clamped_cell(Vector2i(-3, 12), Vector2i(5, 5)) == Vector2i(0, 4));
	CHECK(clamped_cell(Vector2i(2, 3), Vector2i(5, 5)) == Vector2i(2, 3));
}

TEST_CASE("[TileAtlasRules] Cell pixels follow margins, size and separation") {
	const Vector2i margins(2, 3);
	const Vector2i separation(1, 1);
	const Vector2i cell_size(16, 16);

	CHECK(cell_origin(margins, separation, cell_size, Vector2i(0, 0)) == Vector2i(2, 3));
	CHECK(cell_origin(margins, separation, cell_size, Vector2i(1, 2)) == Vector2i(19, 37));
	CHECK(tile_pixels(margins, separation, cell_size, Vector2i(1, 2), Vector2i(2, 1)) == Rect2i(19, 37, 32, 16));
	// A block counts the gaps between its cells, but a single cell has none.
	CHECK(cells_in_pixels(margins, separation, cell_size, Rect2i(1, 1, 2, 3)) == Rect2i(19, 20, 33, 50));
	CHECK(cells_in_pixels(margins, separation, cell_size, Rect2i(1, 1, 1, 1)) == Rect2i(19, 20, 16, 16));
	CHECK(cells_in_pixels(margins, separation, cell_size, Rect2i(1, 1, 0, 0)) == Rect2i(19, 20, 0, 0));
}

TEST_CASE("[TileAtlasRules] A tile reaches past the grid on either axis") {
	CHECK_FALSE(reaches_past_grid(Vector2i(3, 3), Vector2i(2, 2), Vector2i(5, 5)));
	CHECK(reaches_past_grid(Vector2i(4, 3), Vector2i(2, 1), Vector2i(5, 5)));
	CHECK(reaches_past_grid(Vector2i(0, 4), Vector2i(1, 2), Vector2i(5, 5)));
}

TEST_CASE("[TileAtlasRules] The opaque pixel scan covers the region and stops at the first hit") {
	const Rect2i region(2, 2, 3, 3);

	CHECK(has_opaque_pixel(region, [](int in_x, int in_y) { return in_x == 4 && in_y == 4; }));
	// The region ends before x = 5 and y = 5.
	CHECK_FALSE(has_opaque_pixel(region, [](int in_x, int in_y) { return in_x == 5 || in_y == 5 || in_x == 1; }));
	CHECK_FALSE(has_opaque_pixel(Rect2i(2, 2, 0, 4), [](int, int) { return true; }));

	int probes = 0;
	CHECK(has_opaque_pixel(region, [&probes](int, int) {
		probes++;
		return true;
	}));
	CHECK(probes == 1);
}

TEST_CASE("[TileAtlasRules] Indexed names need the prefix and a whole number") {
	int index = -99;
	CHECK(parse_indexed_name("physics_layer_3", "physics_layer_", index));
	CHECK(index == 3);
	CHECK(parse_indexed_name("physics_layer_-1", "physics_layer_", index));
	CHECK(index == -1);

	index = -99;
	CHECK_FALSE(parse_indexed_name("physics_layer_x", "physics_layer_", index));
	CHECK_FALSE(parse_indexed_name("physics_layer_", "physics_layer_", index));
	CHECK_FALSE(parse_indexed_name("occlusion_layer_3", "physics_layer_", index));
	CHECK(index == -99);
}

TEST_CASE("[TileAtlasRules] Animation frame paths give the frame and the field") {
	int frame = -1;
	String field;
	CHECK(parse_animation_frame_path("animation_frame_2/duration", frame, field));
	CHECK(frame == 2);
	CHECK(field == "duration");

	CHECK_FALSE(parse_animation_frame_path("animation_frame_x/duration", frame, field));
	CHECK_FALSE(parse_animation_frame_path("animation_frame_2", frame, field));
	CHECK_FALSE(parse_animation_frame_path("animation_frame_2/a/b", frame, field));
	CHECK_FALSE(parse_animation_frame_path("animation_columns", frame, field));
}

TEST_CASE("[TileAtlasRules] Stored tile keys start with the coordinates") {
	Vector2i coords;
	CHECK(parse_tile_key("3:4/0/probability", coords));
	CHECK(coords == Vector2i(3, 4));
	CHECK(parse_tile_key("-1:7", coords));
	CHECK(coords == Vector2i(-1, 7));

	CHECK_FALSE(parse_tile_key("texture", coords));
	CHECK_FALSE(parse_tile_key("a:b/0/probability", coords));
	CHECK_FALSE(parse_tile_key("1:2:3/0/probability", coords));
	CHECK_FALSE(parse_tile_key("", coords));
}

TEST_CASE("[TileAtlasRules] An alternative key names its alternative in the second part") {
	CHECK(is_alternative_key("3:4/2/probability", 2));
	CHECK_FALSE(is_alternative_key("3:4/2/probability", 1));
	CHECK_FALSE(is_alternative_key("3:4/x/probability", 0));
	CHECK_FALSE(is_alternative_key("3:4", 0));
}

TEST_CASE("[TileAtlasRules] Properties are grouped by tile in listing order") {
	List<PropertyInfo> properties;
	properties.push_back(PropertyInfo(Variant::OBJECT, "texture"));
	properties.push_back(PropertyInfo(Variant::FLOAT, "1:2/0/probability"));
	properties.push_back(PropertyInfo(Variant::COLOR, "1:2/0/modulate"));
	properties.push_back(PropertyInfo(Variant::FLOAT, "3:4/0/probability"));
	properties.push_back(PropertyInfo(Variant::VECTOR2I, "margins"));

	const HashMap<Vector2i, Vector<String>> grouped = group_by_tile(properties);
	CHECK(grouped.size() == 2);
	REQUIRE(grouped.has(Vector2i(1, 2)));
	CHECK(grouped[Vector2i(1, 2)].size() == 2);
	CHECK(grouped[Vector2i(1, 2)][0] == "1:2/0/probability");
	CHECK(grouped[Vector2i(1, 2)][1] == "1:2/0/modulate");
	REQUIRE(grouped.has(Vector2i(3, 4)));
	CHECK(grouped[Vector2i(3, 4)].size() == 1);
}

TEST_CASE("[TileAtlasRules] The tally keeps the properties every tile lists, in the first tile's order") {
	List<PropertyInfo> first;
	first.push_back(PropertyInfo(Variant::NIL, "TileData", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_CATEGORY));
	first.push_back(PropertyInfo(Variant::INT, "z_index"));
	first.push_back(PropertyInfo(Variant::BOOL, "flip_h"));
	first.push_back(PropertyInfo(Variant::COLOR, "modulate"));
	first.push_back(PropertyInfo(Variant::FLOAT, "probability"));

	List<PropertyInfo> second;
	second.push_back(PropertyInfo(Variant::NIL, "TileData", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_CATEGORY));
	second.push_back(PropertyInfo(Variant::FLOAT, "probability"));
	second.push_back(PropertyInfo(Variant::BOOL, "flip_h"));
	// Same name, other type: the two tiles do not share it.
	second.push_back(PropertyInfo(Variant::INT, "modulate"));
	second.push_back(PropertyInfo(Variant::INT, "z_index"));

	CommonPropertyTally tally;
	tally.add_tile(first, true);
	tally.add_tile(second, true);

	const Vector<PropertyInfo> shared = tally.shared_by(2);
	REQUIRE(shared.size() == 3);
	CHECK(shared[0].name == "z_index");
	CHECK(shared[1].name == "flip_h");
	CHECK(shared[2].name == "probability");
}

TEST_CASE("[TileAtlasRules] The transform flags are dropped for tiles that ignore them") {
	List<PropertyInfo> properties;
	properties.push_back(PropertyInfo(Variant::BOOL, "flip_h"));
	properties.push_back(PropertyInfo(Variant::BOOL, "flip_v"));
	properties.push_back(PropertyInfo(Variant::BOOL, "transpose"));
	properties.push_back(PropertyInfo(Variant::INT, "z_index"));

	CommonPropertyTally with_transform;
	with_transform.add_tile(properties, true);
	CHECK(with_transform.shared_by(1).size() == 4);

	CommonPropertyTally without_transform;
	without_transform.add_tile(properties, false);
	const Vector<PropertyInfo> kept = without_transform.shared_by(1);
	REQUIRE(kept.size() == 1);
	CHECK(kept[0].name == "z_index");
}

TEST_CASE("[TileAtlasRules] A property listed twice counts once per occurrence") {
	List<PropertyInfo> twice;
	twice.push_back(PropertyInfo(Variant::INT, "layer/size"));
	twice.push_back(PropertyInfo(Variant::INT, "layer/size"));

	List<PropertyInfo> once;
	once.push_back(PropertyInfo(Variant::INT, "layer/size"));

	CommonPropertyTally tally;
	tally.add_tile(twice, true);
	tally.add_tile(twice, true);
	tally.add_tile(once, true);

	// Every tile has the first occurrence, but only two of three have the second.
	CHECK(tally.shared_by(3).size() == 1);
	CHECK(tally.shared_by(2).size() == 1);
	CHECK(tally.shared_by(1).size() == 0);
}

} // namespace TestTileAtlasRules

#endif // TOOLS_ENABLED

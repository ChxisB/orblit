/**************************************************************************/
/*  test_tile_map_layer_editor_rules.h                                    */

#pragma once

#include "tests/test_macros.h"

#ifdef TOOLS_ENABLED

#include "../editor/tile_map_layer_editor_rules.h"
#include "../tile_set.h"

namespace TestTileMapLayerEditorRules {

using namespace TileMapLayerEditorRules;

TEST_CASE("[TileMapLayerEditorRules] The picker and control decide before the tool does") {
	CHECK(stroke_for_press(Tool::PAINT, true, false, false) == Stroke::PICK);
	CHECK(stroke_for_press(Tool::BUCKET, true, true, true) == Stroke::PICK);
	CHECK(stroke_for_press(Tool::RECT, false, true, false) == Stroke::PICK);
	CHECK(stroke_for_press(Tool::PAINT, false, true, true) == Stroke::RECT);
	CHECK(stroke_for_press(Tool::PAINT, false, false, true) == Stroke::LINE);
	CHECK(stroke_for_press(Tool::PAINT, false, false, false) == Stroke::PAINT);
}

TEST_CASE("[TileMapLayerEditorRules] Each drawing tool keeps its own stroke") {
	CHECK(drawing_stroke_for_tool(Tool::LINE, false, false) == Stroke::LINE);
	CHECK(drawing_stroke_for_tool(Tool::LINE, true, true) == Stroke::LINE);
	CHECK(drawing_stroke_for_tool(Tool::RECT, false, true) == Stroke::RECT);
	CHECK(drawing_stroke_for_tool(Tool::BUCKET, false, false) == Stroke::BUCKET);
	CHECK(drawing_stroke_for_tool(Tool::SELECT, false, false) == Stroke::NONE);
	CHECK(drawing_stroke_for_tool(Tool::OTHER, true, true) == Stroke::NONE);
	CHECK(drawing_stroke_for_tool(Tool::PAINT, true, false) == Stroke::NONE);
}

TEST_CASE("[TileMapLayerEditorRules] Pattern cells move with the pattern transform") {
	const Vector2i size(3, 2);
	CHECK(transformed_cell(PatternTransform::ROTATE_LEFT, Vector2i(0, 0), size) == Vector2i(0, 2));
	CHECK(transformed_cell(PatternTransform::ROTATE_RIGHT, Vector2i(0, 0), size) == Vector2i(1, 0));
	CHECK(transformed_cell(PatternTransform::FLIP_H, Vector2i(0, 0), size) == Vector2i(2, 0));
	CHECK(transformed_cell(PatternTransform::FLIP_V, Vector2i(0, 0), size) == Vector2i(0, 1));
	CHECK(transformed_cell(PatternTransform::ROTATE_LEFT, Vector2i(2, 1), size) == Vector2i(1, 0));
	CHECK(transformed_cell(PatternTransform::ROTATE_RIGHT, Vector2i(2, 1), size) == Vector2i(0, 2));
}

TEST_CASE("[TileMapLayerEditorRules] A turn and its opposite give the same alternative back") {
	for (int flags = 0; flags < 8; flags++) {
		const int alternative = 5 | (flags & 1 ? TileSetAtlasSource::TRANSFORM_FLIP_H : 0) | (flags & 2 ? TileSetAtlasSource::TRANSFORM_FLIP_V : 0) | (flags & 4 ? TileSetAtlasSource::TRANSFORM_TRANSPOSE : 0);
		CHECK(transformed_alternative(transformed_alternative(alternative, PatternTransform::ROTATE_LEFT), PatternTransform::ROTATE_RIGHT) == alternative);
		CHECK(transformed_alternative(transformed_alternative(alternative, PatternTransform::FLIP_H), PatternTransform::FLIP_H) == alternative);
		CHECK(transformed_alternative(transformed_alternative(alternative, PatternTransform::FLIP_V), PatternTransform::FLIP_V) == alternative);

		int turned = alternative;
		for (int turn = 0; turn < 4; turn++) {
			turned = transformed_alternative(turned, PatternTransform::ROTATE_RIGHT);
		}
		CHECK(turned == alternative);
		CHECK(TileSetAtlasSource::alternative_no_transform(transformed_alternative(alternative, PatternTransform::ROTATE_LEFT)) == 5);
	}
}

TEST_CASE("[TileMapLayerEditorRules] A left turn of a plain tile flips only the transpose flag") {
	CHECK(transformed_alternative(0, PatternTransform::ROTATE_LEFT) == TileSetAtlasSource::TRANSFORM_FLIP_V + TileSetAtlasSource::TRANSFORM_TRANSPOSE);
	CHECK(transformed_alternative(0, PatternTransform::ROTATE_RIGHT) == TileSetAtlasSource::TRANSFORM_FLIP_H + TileSetAtlasSource::TRANSFORM_TRANSPOSE);
}

TEST_CASE("[TileMapLayerEditorRules] A pattern repeats on both sides of its origin") {
	const Vector2i size(3, 2);
	CHECK(wrapped_pattern_cell(Vector2i(4, 2), size) == Vector2i(1, 0));
	CHECK(wrapped_pattern_cell(Vector2i(-1, 5), size) == Vector2i(2, 1));
	CHECK(wrapped_pattern_cell(Vector2i(-3, -4), size) == Vector2i(0, 0));
}

TEST_CASE("[TileMapLayerEditorRules] Pattern copies tile a rectangle column by column") {
	Vector<Vector2i> origins;
	for_each_pattern_origin(Rect2i(Vector2i(10, 20), Vector2i(5, 2)), Vector2i(2, 2), false, false, [&](const Vector2i &in_origin) {
		origins.push_back(in_origin);
	});
	REQUIRE(origins.size() == 6);
	CHECK(origins[0] == Vector2i(10, 20));
	CHECK(origins[1] == Vector2i(10, 22));
	CHECK(origins[2] == Vector2i(12, 20));
	CHECK(origins[5] == Vector2i(14, 22));
}

TEST_CASE("[TileMapLayerEditorRules] A rectangle aligned to its far side puts the partial copy near") {
	Vector<Vector2i> origins;
	for_each_pattern_origin(Rect2i(Vector2i(10, 20), Vector2i(5, 2)), Vector2i(2, 2), true, false, [&](const Vector2i &in_origin) {
		origins.push_back(in_origin);
	});
	REQUIRE(origins.size() == 6);
	CHECK(origins[0] == Vector2i(9, 20));
	CHECK(origins[2] == Vector2i(11, 20));
}

TEST_CASE("[TileMapLayerEditorRules] A flood fill visits the last found cell first and each cell once") {
	const auto inside = [](const Vector2i &in_coords) {
		return in_coords.x >= 0 && in_coords.x <= 1 && in_coords.y >= 0 && in_coords.y <= 1;
	};
	const auto around = [](const Vector2i &in_coords) {
		Vector<Vector2i> cells;
		cells.push_back(in_coords + Vector2i(1, 0));
		cells.push_back(in_coords + Vector2i(-1, 0));
		cells.push_back(in_coords + Vector2i(0, 1));
		cells.push_back(in_coords + Vector2i(0, -1));
		return cells;
	};

	Vector<Vector2i> visited;
	flood_visit(Vector2i(0, 0), inside, around, [&](const Vector2i &in_coords) {
		visited.push_back(in_coords);
	});
	REQUIRE(visited.size() == 4);
	CHECK(visited[0] == Vector2i(0, 0));
	CHECK(visited[1] == Vector2i(0, 1));
	CHECK(visited[2] == Vector2i(1, 1));
	CHECK(visited[3] == Vector2i(1, 0));
}

TEST_CASE("[TileMapLayerEditorRules] A flood fill that starts outside the match visits nothing") {
	int count = 0;
	flood_visit(
			Vector2i(9, 9),
			[](const Vector2i &) { return false; },
			[](const Vector2i &) { return Vector<Vector2i>(); },
			[&](const Vector2i &) { count++; });
	CHECK(count == 0);
}

TEST_CASE("[TileMapLayerEditorRules] Cells of a rectangle come column by column without the far edge") {
	Vector<Vector2i> cells;
	for_each_cell(Rect2i(Vector2i(1, 2), Vector2i(2, 2)), [&](const Vector2i &in_coords) {
		cells.push_back(in_coords);
	});
	REQUIRE(cells.size() == 4);
	CHECK(cells[0] == Vector2i(1, 2));
	CHECK(cells[1] == Vector2i(1, 3));
	CHECK(cells[2] == Vector2i(2, 2));
	CHECK(cells[3] == Vector2i(2, 3));

	int empty_count = 0;
	for_each_cell(Rect2i(Vector2i(1, 2), Vector2i(0, 5)), [&](const Vector2i &) { empty_count++; });
	CHECK(empty_count == 0);
}

TEST_CASE("[TileMapLayerEditorRules] Both end cells of a drag are inside its rectangle") {
	const Rect2i forward = inclusive_rect(Vector2i(1, 2), Vector2i(3, 4));
	CHECK(forward == Rect2i(Vector2i(1, 2), Vector2i(3, 3)));
	const Rect2i backward = inclusive_rect(Vector2i(3, 4), Vector2i(1, 2));
	CHECK(backward == forward);
	CHECK(inclusive_rect(Vector2i(2, 2), Vector2i(2, 2)) == Rect2i(Vector2i(2, 2), Vector2i(1, 1)));
}

TEST_CASE("[TileMapLayerEditorRules] The bounds of a map hold every key, a terrain preview misses the far edge") {
	HashMap<Vector2i, int> cells;
	cells[Vector2i(2, 3)] = 0;
	cells[Vector2i(5, 1)] = 0;
	const Rect2i bounds = bounds_of_keys(cells);
	CHECK(bounds == Rect2i(Vector2i(2, 1), Vector2i(4, 3)));

	RBSet<Vector2i> selection;
	selection.insert(Vector2i(2, 3));
	selection.insert(Vector2i(5, 1));
	const Rect2i preview = terrain_preview_bounds(selection);
	CHECK(preview.has_point(Vector2i(2, 3)));
	CHECK_FALSE(preview.has_point(Vector2i(5, 1)));
}

TEST_CASE("[TileMapLayerEditorRules] The preview grid fades at its border") {
	const Vector2i size(20, 20);
	CHECK(grid_opacity(Vector2i(0, 0), size, 5) == doctest::Approx(0.1));
	CHECK(grid_opacity(Vector2i(10, 10), size, 5) == doctest::Approx(1.0));
	CHECK(grid_opacity(Vector2i(2, 10), size, 5) == doctest::Approx(0.5));
	CHECK(grid_opacity(Vector2i(10, 19), size, 5) == doctest::Approx(0.1));
}

TEST_CASE("[TileMapLayerEditorRules] The least corner of a selection is zero when it is empty") {
	RBSet<Vector2i> selection;
	CHECK(min_corner(selection) == Vector2i(0, 0));
	selection.insert(Vector2i(3, 1));
	selection.insert(Vector2i(2, 5));
	CHECK(min_corner(selection) == Vector2i(2, 1));
}

TEST_CASE("[TileMapLayerEditorRules] Picked cells share a source or turn mixed") {
	CHECK(combine_picked_source(-1, 4) == 4);
	CHECK(combine_picked_source(4, 4) == 4);
	CHECK(combine_picked_source(4, 5) == -2);
	CHECK(combine_picked_source(-2, 4) == -2);
}

TEST_CASE("[TileMapLayerEditorRules] Stepping through layers wraps at both ends") {
	CHECK(cycled_index(0, -1, 3) == 2);
	CHECK(cycled_index(2, 1, 3) == 0);
	CHECK(cycled_index(-1, 1, 3) == 0);
	CHECK(cycled_index(-1, -1, 3) == 1);
	CHECK(cycled_index(0, 1, 0) == 0);
}

TEST_CASE("[TileMapLayerEditorRules] Layers above the edited one are marked above") {
	CHECK(layer_highlight(true, true, 5, 0) == LayerHighlight::DEFAULT);
	CHECK(layer_highlight(false, true, -3, 0) == LayerHighlight::ABOVE);
	CHECK(layer_highlight(false, false, 2, 0) == LayerHighlight::ABOVE);
	CHECK(layer_highlight(false, false, 0, 0) == LayerHighlight::BELOW);
	CHECK(layer_highlight(false, false, -1, 0) == LayerHighlight::BELOW);
}

TEST_CASE("[TileMapLayerEditorRules] A wide rectangle loses the same amount on both sides") {
	const Rect2i trimmed = trimmed_to_extent(Rect2i(Vector2i(0, 0), Vector2i(250, 40)), 100);
	CHECK(trimmed == Rect2i(Vector2i(75, 0), Vector2i(100, 40)));
	CHECK(trimmed_to_extent(Rect2i(Vector2i(3, 4), Vector2i(100, 100)), 100) == Rect2i(Vector2i(3, 4), Vector2i(100, 100)));
	// The trim rounds down, so an odd excess leaves the rectangle one cell too wide.
	CHECK(trimmed_to_extent(Rect2i(Vector2i(0, 0), Vector2i(101, 5)), 100).size == Vector2i(101, 5));
}

TEST_CASE("[TileMapLayerEditorRules] The overlay fades out as tiles shrink on screen") {
	CHECK(overlay_fade(Vector2(40, 40)) == doctest::Approx(1.0));
	CHECK(overlay_fade(Vector2(7.5, 40)) == doctest::Approx(0.5));
	CHECK(overlay_fade(Vector2(5, 40)) == doctest::Approx(0.0));
	CHECK(overlay_fade(Vector2(2, 40)) < 0);
}

TEST_CASE("[TileMapLayerEditorRules] The warning icon follows the short side of its texture") {
	CHECK(missing_tile_icon_size(Vector2(8, 16), Vector2i(30, 45)) == Vector2(10, 20));
	CHECK(missing_tile_icon_size(Vector2(16, 8), Vector2i(30, 45)) == Vector2(30, 15));
	CHECK(missing_tile_icon_size(Vector2(16, 16), Vector2i(32, 32)) == Vector2(10, 10));
}

TEST_CASE("[TileMapLayerEditorRules] A half offset line along a row steps one cell at a time") {
	const Vector<Vector2i> line = stacked_half_offset_line(Vector2i(0, 0), Vector2i(4, 0));
	REQUIRE(line.size() == 5);
	for (int i = 0; i < line.size(); i++) {
		CHECK(line[i] == Vector2i(i, 0));
	}
}

TEST_CASE("[TileMapLayerEditorRules] A half offset line down a column keeps its column") {
	const Vector<Vector2i> line = stacked_half_offset_line(Vector2i(0, 0), Vector2i(0, 3));
	REQUIRE(line.size() == 4);
	for (int i = 0; i < line.size(); i++) {
		CHECK(line[i] == Vector2i(0, i));
	}
}

TEST_CASE("[TileMapLayerEditorRules] A half offset line is connected and ends where it should") {
	for (int x = -6; x <= 6; x++) {
		for (int y = -6; y <= 6; y++) {
			const Vector2i from(1, 2);
			const Vector2i to = from + Vector2i(x, y);
			const Vector<Vector2i> line = stacked_half_offset_line(from, to);
			REQUIRE(line.size() >= 1);
			CHECK(line[0] == from);
			CHECK(line[line.size() - 1] == to);
			for (int i = 1; i < line.size(); i++) {
				const Vector2i step = line[i] - line[i - 1];
				CHECK(Math::abs(step.x) <= 1);
				CHECK(Math::abs(step.y) <= 1);
				CHECK(step != Vector2i());
			}
		}
	}
}

} // namespace TestTileMapLayerEditorRules

#endif // TOOLS_ENABLED

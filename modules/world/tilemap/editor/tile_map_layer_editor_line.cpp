/**************************************************************************/
/*  tile_map_layer_editor_line.cpp                                        */

#include "../tile_map_layer.h"
#include "tile_map_layer_editor.h"
#include "tile_map_layer_editor_rules.h"

#include "core/math/geometry_planar.h"

namespace TileMapLayerEditorRules {

namespace {

// The sideways part of a step to the next row. Odd rows sit half a cell to the right, so the
// neighbor above or below is at a different column depending on the row we leave.
int sideways_shift(int in_row, int in_sign_x, bool in_toward_sign) {
	const bool odd_row = (in_row % 2) != 0;
	if (in_toward_sign) {
		return odd_row != (in_sign_x < 0) ? in_sign_x : 0;
	}
	return odd_row != (in_sign_x > 0) ? -in_sign_x : 0;
}

// Error terms of the line, in half cell units along x.
class StackedLineWalker {
	Vector2i sign;
	Vector2i steps;
	int error = 0;

public:
	StackedLineWalker(const Vector2i &in_from, const Vector2i &in_to) {
		const Vector2i whole = in_to - in_from;
		const Vector2i half_cells(2 * whole.x + Math::abs(in_to.y % 2) - Math::abs(in_from.y % 2), whole.y);
		sign = half_cells.sign();
		steps = half_cells.abs();
	}

	[[nodiscard]] Vector2i step_from(const Vector2i &in_current) {
		return steps.y < steps.x ? step_along_x(in_current) : step_along_y(in_current);
	}

private:
	Vector2i step_along_x(const Vector2i &in_current) {
		error += 3 * steps.y;
		if (error > steps.x) {
			error -= 3 * steps.x;
			return in_current + Vector2i(sideways_shift(in_current.y, sign.x, true), sign.y);
		}
		error += 3 * steps.y;
		return in_current + Vector2i(sign.x, 0);
	}

	Vector2i step_along_y(const Vector2i &in_current) {
		error += steps.x;
		const bool leans_toward_sign = error > 0;
		error += leans_toward_sign ? -steps.y : steps.y;
		return in_current + Vector2i(sideways_shift(in_current.y, sign.x, leans_toward_sign), sign.y);
	}
};

} // namespace

Vector<Vector2i> stacked_half_offset_line(const Vector2i &in_from, const Vector2i &in_to) {
	StackedLineWalker walker(in_from, in_to);
	Vector<Vector2i> cells;
	Vector2i current = in_from;
	cells.push_back(current);
	while (current != in_to) {
		current = walker.step_from(current);
		cells.push_back(current);
	}
	return cells;
}

} // namespace TileMapLayerEditorRules

namespace {

// Half offset tiles are walked in the stacked layout with rows along x. A tile set with
// vertical offsets has its columns and rows swapped for that.
Vector<Vector2i> half_offset_line(const Ref<TileSet> &in_tile_set, const Vector2i &in_from, const Vector2i &in_to) {
	const TileSet::TileOffsetAxis axis = in_tile_set->get_tile_offset_axis();
	const TileSet::TileLayout layout = in_tile_set->get_tile_layout();
	const bool swapped = axis == TileSet::TILE_OFFSET_AXIS_VERTICAL;

	const auto to_stacked = [&](const Vector2i &in_cell) {
		const Vector2i stacked = TileSet::transform_coords_layout(in_cell, axis, layout, TileSet::TILE_LAYOUT_STACKED);
		return swapped ? Vector2i(stacked.y, stacked.x) : stacked;
	};
	const auto from_stacked = [&](const Vector2i &in_stacked) {
		const Vector2i cell = swapped ? Vector2i(in_stacked.y, in_stacked.x) : in_stacked;
		return TileSet::transform_coords_layout(cell, axis, TileSet::TILE_LAYOUT_STACKED, layout);
	};

	Vector<Vector2i> cells;
	for (const Vector2i &stacked : TileMapLayerEditorRules::stacked_half_offset_line(to_stacked(in_from), to_stacked(in_to))) {
		cells.push_back(from_stacked(stacked));
	}
	return cells;
}

} // namespace

Vector<Vector2i> TileMapLayerEditor::get_line(const TileMapLayer *in_tile_map_layer, Vector2i in_from_cell, Vector2i in_to_cell) {
	RETURN_VALUE_IF_NULL(in_tile_map_layer, Vector<Vector2i>());

	Ref<TileSet> tile_set = in_tile_map_layer->get_tile_set();
	RETURN_VALUE_IF(tile_set.is_null(), Vector<Vector2i>());

	if (tile_set->get_tile_shape() == TileSet::TILE_SHAPE_SQUARE) {
		return Geometry2D::bresenham_line(in_from_cell, in_to_cell);
	}
	return half_offset_line(tile_set, in_from_cell, in_to_cell);
}

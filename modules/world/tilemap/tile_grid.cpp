/**************************************************************************/
/*  tile_grid.cpp                                                         */

#include "tile_grid.h"

/*
 * Isometric, hexagon and half offset square cells are all rows shifted by half
 * a cell. They differ only in how far the rows overlap. A vertical offset axis
 * is the horizontal one with x and y swapped, so only horizontal math is here.
 */
namespace tile_grid_detail {

Vector2i swapped(const Vector2i &in_cell) {
	return Vector2i(in_cell.y, in_cell.x);
}

Vector2 swapped(const Vector2 &in_point) {
	return Vector2(in_point.y, in_point.x);
}

// The layout that looks the same once x and y are swapped.
TileSet::TileLayout mirrored(TileSet::TileLayout in_layout) {
	switch (in_layout) {
		case TileSet::TILE_LAYOUT_STAIRS_RIGHT:
			return TileSet::TILE_LAYOUT_STAIRS_DOWN;
		case TileSet::TILE_LAYOUT_STAIRS_DOWN:
			return TileSet::TILE_LAYOUT_STAIRS_RIGHT;
		case TileSet::TILE_LAYOUT_DIAMOND_RIGHT:
			return TileSet::TILE_LAYOUT_DIAMOND_DOWN;
		case TileSet::TILE_LAYOUT_DIAMOND_DOWN:
			return TileSet::TILE_LAYOUT_DIAMOND_RIGHT;
		default:
			return in_layout;
	}
}

// Distance between rows, as a share of the tile height.
double row_spacing(TileSet::TileShape in_shape) {
	switch (in_shape) {
		case TileSet::TILE_SHAPE_ISOMETRIC:
			return 0.5;
		case TileSet::TILE_SHAPE_HEXAGON:
			return 0.75;
		default:
			return 1.0;
	}
}

// Position of a cell in units of one cell width and one row.
Vector2 row_position(const Vector2 &in_cell, TileSet::TileLayout in_layout) {
	switch (in_layout) {
		case TileSet::TILE_LAYOUT_STACKED:
			return Vector2(in_cell.x + (Math::posmod(in_cell.y, 2) == 0 ? 0.0 : 0.5), in_cell.y);
		case TileSet::TILE_LAYOUT_STACKED_OFFSET:
			return Vector2(in_cell.x + (Math::posmod(in_cell.y, 2) == 1 ? 0.0 : 0.5), in_cell.y);
		case TileSet::TILE_LAYOUT_STAIRS_RIGHT:
			return Vector2(in_cell.x + in_cell.y / 2, in_cell.y);
		case TileSet::TILE_LAYOUT_STAIRS_DOWN:
			return Vector2(in_cell.x / 2, in_cell.y * 2 + in_cell.x);
		case TileSet::TILE_LAYOUT_DIAMOND_RIGHT:
			return Vector2((in_cell.x + in_cell.y) / 2, in_cell.y - in_cell.x);
		case TileSet::TILE_LAYOUT_DIAMOND_DOWN:
			return Vector2((in_cell.x - in_cell.y) / 2, in_cell.y + in_cell.x);
	}
	return in_cell;
}

// A point inside the rectangle of one row, and the two cells above it that may own it.
struct RowPick {
	Vector2 cell;
	bool is_above_left = false;
	bool is_above_right = false;
};

/*
 * Rows overlap the one above, so the top corners of a row rectangle belong to
 * other cells. A point exactly on an edge goes to the cell on the side that
 * matches the offset axis before the swap, hence the two tie rules.
 */
RowPick pick_row_cell(const Vector2 &in_point, TileSet::TileLayout in_layout, double in_spacing, TileSet::TileOffsetAxis in_axis) {
	const bool horizontal = in_axis == TileSet::TILE_OFFSET_AXIS_HORIZONTAL;
	RowPick pick;
	if (Math::posmod(Math::floor(in_point.y), 2) ^ (in_layout == TileSet::TILE_LAYOUT_STACKED_OFFSET)) {
		pick.cell = Vector2(Math::floor(in_point.x + 0.5) - 0.5, Math::floor(in_point.y));
	} else {
		pick.cell = in_point.floor();
	}

	const double slope = 1.0 / in_spacing - 1;
	const Vector2 from_top = (in_point - pick.cell) - Vector2(0.5, 0.0);
	const real_t left_side = from_top.cross(Vector2(-0.5, slope));
	const real_t right_side = from_top.cross(Vector2(0.5, slope));
	pick.is_above_left = horizontal ? left_side <= 0 : left_side < 0;
	pick.is_above_right = horizontal ? right_side > 0 : right_side >= 0;
	return pick;
}

// The cell of a row pick, and the steps from it to the two cells above.
struct RowCells {
	Vector2 own;
	Vector2i above_left;
	Vector2i above_right;
};

RowCells row_cells(const Vector2 &in_cell, TileSet::TileLayout in_layout) {
	switch (in_layout) {
		case TileSet::TILE_LAYOUT_STAIRS_RIGHT:
			return { Vector2(in_cell.x - in_cell.y / 2, in_cell.y).floor(), Vector2i(0, -1), Vector2i(1, -1) };
		case TileSet::TILE_LAYOUT_STAIRS_DOWN:
			return { Vector2(in_cell.x * 2, in_cell.y / 2 - in_cell.x).floor(), Vector2i(-1, 0), Vector2i(1, -1) };
		case TileSet::TILE_LAYOUT_DIAMOND_RIGHT:
			return { Vector2(in_cell.x - in_cell.y / 2, in_cell.y / 2 + in_cell.x).floor(), Vector2i(0, -1), Vector2i(1, 0) };
		case TileSet::TILE_LAYOUT_DIAMOND_DOWN:
			return { Vector2(in_cell.x + in_cell.y / 2, in_cell.y / 2 - in_cell.x).floor(), Vector2i(-1, 0), Vector2i(0, -1) };
		default: {
			const Vector2 own = in_cell.floor();
			const bool odd = Math::posmod(Math::floor(own.y), 2) ^ (in_layout == TileSet::TILE_LAYOUT_STACKED_OFFSET);
			return { own, Vector2i(odd ? 0 : -1, -1), Vector2i(odd ? 1 : 0, -1) };
		}
	}
}

// Half of a number, rounded down also when it is negative.
int floor_half(int in_value) {
	return (in_value - (in_value & 1)) / 2;
}

int ceil_half(int in_value) {
	return in_value - floor_half(in_value);
}

Vector2i to_stacked(const Vector2i &in_cell, TileSet::TileLayout in_layout) {
	const int x = in_cell.x;
	const int y = in_cell.y;
	switch (in_layout) {
		case TileSet::TILE_LAYOUT_STACKED_OFFSET:
			return Vector2i(y % 2 ? x - 1 : x, y);
		case TileSet::TILE_LAYOUT_STAIRS_RIGHT:
			return Vector2i(x + floor_half(y), y);
		case TileSet::TILE_LAYOUT_STAIRS_DOWN:
			return Vector2i(floor_half(x), x + y * 2);
		case TileSet::TILE_LAYOUT_DIAMOND_RIGHT:
			return Vector2i(floor_half(x + y), y - x);
		case TileSet::TILE_LAYOUT_DIAMOND_DOWN:
			return Vector2i(floor_half(x - y), x + y);
		default:
			return in_cell;
	}
}

Vector2i from_stacked(const Vector2i &in_cell, TileSet::TileLayout in_layout) {
	const int x = in_cell.x;
	const int y = in_cell.y;
	switch (in_layout) {
		case TileSet::TILE_LAYOUT_STACKED_OFFSET:
			return Vector2i(y % 2 ? x + 1 : x, y);
		case TileSet::TILE_LAYOUT_STAIRS_RIGHT:
			return Vector2i(x - floor_half(y), y);
		case TileSet::TILE_LAYOUT_STAIRS_DOWN:
			return Vector2i(x * 2 + (y & 1), floor_half(y) - x);
		case TileSet::TILE_LAYOUT_DIAMOND_RIGHT:
			return Vector2i(x - floor_half(y), x + ceil_half(y));
		case TileSet::TILE_LAYOUT_DIAMOND_DOWN:
			return Vector2i(x + ceil_half(y), floor_half(y) - x);
		default:
			return in_cell;
	}
}

bool is_cell_neighbor(int in_neighbor) {
	return in_neighbor >= 0 && in_neighbor < TileSet::CELL_NEIGHBOR_MAX;
}

// Index 0 to 7 of the direction, clockwise from the right, after swapping x and y if asked.
int direction_slot(TileSet::CellNeighbor in_neighbor, bool in_is_swapped) {
	const int slot = int(in_neighbor) / 2;
	return in_is_swapped ? (2 - slot + 8) % 8 : slot;
}

// The step to a neighbor in a stacked layout, by direction slot.
Vector2i stacked_step(int in_slot, bool in_is_odd_row) {
	const int east = in_is_odd_row ? 1 : 0;
	const int west = in_is_odd_row ? 0 : -1;
	const Vector2i steps[8] = {
		Vector2i(1, 0),
		Vector2i(east, 1),
		Vector2i(0, 2),
		Vector2i(west, 1),
		Vector2i(-1, 0),
		Vector2i(west, -1),
		Vector2i(0, -2),
		Vector2i(east, -1),
	};
	return steps[in_slot];
}

} // namespace tile_grid_detail

Vector2 TileGrid::map_to_local(const Vector2i &in_cell) const {
	const bool vertical = axis == TileSet::TILE_OFFSET_AXIS_VERTICAL;
	Vector2 position = vertical ? tile_grid_detail::swapped(Vector2(in_cell)) : Vector2(in_cell);
	if (shape != TileSet::TILE_SHAPE_SQUARE) {
		position = tile_grid_detail::row_position(position, vertical ? tile_grid_detail::mirrored(layout) : layout);
	}
	position.y *= tile_grid_detail::row_spacing(shape);
	if (vertical) {
		position = tile_grid_detail::swapped(position);
	}
	return (position + Vector2(0.5, 0.5)) * tile_size;
}

Vector2i TileGrid::local_to_map(const Vector2 &in_position) const {
	Vector2 point = in_position;
	point /= tile_size;
	if (shape == TileSet::TILE_SHAPE_SQUARE) {
		// The nudge keeps a position on an edge in the next cell despite rounding.
		return Vector2i((point + Vector2(0.00005, 0.00005)).floor());
	}

	const bool vertical = axis == TileSet::TILE_OFFSET_AXIS_VERTICAL;
	const TileSet::TileLayout row_layout = vertical ? tile_grid_detail::mirrored(layout) : layout;
	if (vertical) {
		point = tile_grid_detail::swapped(point);
	}
	const double spacing = tile_grid_detail::row_spacing(shape);
	point.y /= spacing;

	const tile_grid_detail::RowPick pick = tile_grid_detail::pick_row_cell(point, row_layout, spacing, axis);
	const tile_grid_detail::RowCells cells = tile_grid_detail::row_cells(pick.cell, row_layout);
	Vector2i cell = Vector2i(cells.own);
	if (pick.is_above_left) {
		cell += cells.above_left;
	} else if (pick.is_above_right) {
		cell += cells.above_right;
	}
	return vertical ? tile_grid_detail::swapped(cell) : cell;
}

bool TileGrid::has_neighbor(TileSet::CellNeighbor in_neighbor) const {
	const int index = int(in_neighbor);
	if (!tile_grid_detail::is_cell_neighbor(index)) {
		return false;
	}
	switch (shape) {
		case TileSet::TILE_SHAPE_SQUARE:
			return index % 4 == 0 || index % 4 == 3;
		case TileSet::TILE_SHAPE_ISOMETRIC:
			return index % 4 == 1 || index % 4 == 2;
		default: {
			// Six sides: all but the two that point along the rows' stacking axis.
			const int missing = axis == TileSet::TILE_OFFSET_AXIS_HORIZONTAL ? 4 : 0;
			return index % 2 == 0 && index % 8 != missing;
		}
	}
}

Vector2i TileGrid::neighbor_cell(const Vector2i &in_coords, TileSet::CellNeighbor in_neighbor) const {
	if (!has_neighbor(in_neighbor)) {
		RETURN_VALUE_AFTER_ERROR(in_coords);
	}
	if (shape == TileSet::TILE_SHAPE_SQUARE) {
		static const Vector2i STEPS[8] = { { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 } };
		return in_coords + STEPS[int(in_neighbor) / 2];
	}

	const bool vertical = axis == TileSet::TILE_OFFSET_AXIS_VERTICAL;
	const TileSet::TileLayout row_layout = vertical ? tile_grid_detail::mirrored(layout) : layout;
	const Vector2i cell = vertical ? tile_grid_detail::swapped(in_coords) : in_coords;
	const Vector2i stacked = tile_grid_detail::to_stacked(cell, row_layout);
	const Vector2i step = tile_grid_detail::stacked_step(tile_grid_detail::direction_slot(in_neighbor, vertical), stacked.y % 2 != 0);
	const Vector2i neighbor = tile_grid_detail::from_stacked(stacked + step, row_layout);
	return vertical ? tile_grid_detail::swapped(neighbor) : neighbor;
}

Vector2i convert_tile_layout(const Vector2i &in_cell, TileSet::TileOffsetAxis in_axis, TileSet::TileLayout in_from, TileSet::TileLayout in_to) {
	const bool vertical = in_axis == TileSet::TILE_OFFSET_AXIS_VERTICAL;
	const TileSet::TileLayout from = vertical ? tile_grid_detail::mirrored(in_from) : in_from;
	const TileSet::TileLayout to = vertical ? tile_grid_detail::mirrored(in_to) : in_to;
	const Vector2i cell = vertical ? tile_grid_detail::swapped(in_cell) : in_cell;
	const Vector2i result = tile_grid_detail::from_stacked(tile_grid_detail::to_stacked(cell, from), to);
	return vertical ? tile_grid_detail::swapped(result) : result;
}

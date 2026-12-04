/**************************************************************************/
/*  tile_grid.h                                                           */

#pragma once

#include "tile_set.h"

// The settings of a tile set that decide where its cells and terrain areas are.
struct TileGrid {
	TileSet::TileShape shape = TileSet::TILE_SHAPE_SQUARE;
	TileSet::TileLayout layout = TileSet::TILE_LAYOUT_STACKED;
	TileSet::TileOffsetAxis axis = TileSet::TILE_OFFSET_AXIS_HORIZONTAL;
	Vector2i tile_size;

	// The center of a cell.
	[[nodiscard]] Vector2 map_to_local(const Vector2i &in_cell) const;
	// The cell that covers a position.
	[[nodiscard]] Vector2i local_to_map(const Vector2 &in_position) const;
	[[nodiscard]] bool has_neighbor(TileSet::CellNeighbor in_neighbor) const;
	// The cell itself, with an error, when the shape has no such neighbor.
	[[nodiscard]] Vector2i neighbor_cell(const Vector2i &in_cell, TileSet::CellNeighbor in_neighbor) const;
	// Outline of the area that shows a tile's own terrain, around the tile center.
	[[nodiscard]] Vector<Point2> terrain_polygon() const;
	// Outline of the area that shows one peering bit. Empty if the shape lacks the bit.
	[[nodiscard]] Vector<Point2> peering_bit_polygon(TileSet::TerrainMode in_mode, TileSet::CellNeighbor in_bit) const;
};

// The cell that keeps the same neighbors when a map changes its layout.
[[nodiscard]] Vector2i convert_tile_layout(const Vector2i &in_cell, TileSet::TileOffsetAxis in_axis, TileSet::TileLayout in_from, TileSet::TileLayout in_to);

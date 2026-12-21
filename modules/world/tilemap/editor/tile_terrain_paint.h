/**************************************************************************/
/*  tile_terrain_paint.h                                                  */

#pragma once

#include "../tile_set.h"

// Painting terrains onto tiles: which part of a tile a point or a stroke touches, and what a
// tile held before it was painted. The tile space has its origin at the tile's marker position.
namespace TileTerrainPaint {

// The center of a terrain tile, or one of its peering bits.
struct Part {
	static constexpr int CENTER = -1;

	int bit = CENTER;
	Vector<Vector2> polygon;
};

// The center first, then each valid peering bit of the terrain set in order.
[[nodiscard]] Vector<Part> parts_of(TileSet *in_tile_set, int in_terrain_set);

// Paints every part of the tile that holds the point.
void paint_point(TileSet *in_tile_set, TileData *in_tile_data, const Point2 &in_point, int in_terrain);

// Paints every part of the tile that the segment crosses.
void paint_stroke(TileSet *in_tile_set, TileData *in_tile_data, const Point2 &in_from, const Point2 &in_to, int in_terrain);

// The terrain of the last part that holds the point, or -1 when no part does.
[[nodiscard]] int terrain_at(TileSet *in_tile_set, TileData *in_tile_data, const Point2 &in_point);

// What the tile holds: `terrain_set`, `terrain` and `terrain_peering_bits` (-1 for bits the set does not use).
[[nodiscard]] Dictionary snapshot(const TileData *in_tile_data);

} // namespace TileTerrainPaint

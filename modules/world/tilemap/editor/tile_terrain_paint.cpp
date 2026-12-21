/**************************************************************************/
/*  tile_terrain_paint.cpp                                                */

#include "tile_terrain_paint.h"

#include "core/math/geometry_planar.h"

namespace TileTerrainPaint {

namespace {

// Applies `in_apply` to each part of the tile's terrain set that `in_touches` accepts.
template <typename Touches, typename Apply>
void for_touched_parts(TileSet *in_tile_set, const TileData *in_tile_data, Touches in_touches, Apply in_apply) {
	for (const Part &part : parts_of(in_tile_set, in_tile_data->get_terrain_set())) {
		if (in_touches(part.polygon)) {
			in_apply(part);
		}
	}
}

void paint_part(TileData *in_tile_data, const Part &in_part, int in_terrain) {
	if (in_part.bit == Part::CENTER) {
		in_tile_data->set_terrain(in_terrain);
	} else {
		in_tile_data->set_terrain_peering_bit(TileSet::CellNeighbor(in_part.bit), in_terrain);
	}
}

} // namespace

Vector<Part> parts_of(TileSet *in_tile_set, int in_terrain_set) {
	Vector<Part> parts;
	Part center;
	center.polygon = in_tile_set->get_terrain_polygon(in_terrain_set);
	parts.push_back(center);
	for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
		const TileSet::CellNeighbor bit = TileSet::CellNeighbor(i);
		if (in_tile_set->is_valid_terrain_peering_bit(in_terrain_set, bit)) {
			Part part;
			part.bit = i;
			part.polygon = in_tile_set->get_terrain_peering_bit_polygon(in_terrain_set, bit);
			parts.push_back(part);
		}
	}
	return parts;
}

void paint_point(TileSet *in_tile_set, TileData *in_tile_data, const Point2 &in_point, int in_terrain) {
	for_touched_parts(
			in_tile_set, in_tile_data,
			[&](const Vector<Vector2> &polygon) { return Geometry2D::is_point_in_polygon(in_point, polygon); },
			[&](const Part &part) { paint_part(in_tile_data, part, in_terrain); });
}

void paint_stroke(TileSet *in_tile_set, TileData *in_tile_data, const Point2 &in_from, const Point2 &in_to, int in_terrain) {
	for_touched_parts(
			in_tile_set, in_tile_data,
			[&](const Vector<Vector2> &polygon) { return Geometry2D::is_segment_intersecting_polygon(in_from, in_to, polygon); },
			[&](const Part &part) { paint_part(in_tile_data, part, in_terrain); });
}

int terrain_at(TileSet *in_tile_set, TileData *in_tile_data, const Point2 &in_point) {
	int terrain = -1;
	for_touched_parts(
			in_tile_set, in_tile_data,
			[&](const Vector<Vector2> &polygon) { return Geometry2D::is_point_in_polygon(in_point, polygon); },
			[&](const Part &part) {
				terrain = part.bit == Part::CENTER ? in_tile_data->get_terrain() : in_tile_data->get_terrain_peering_bit(TileSet::CellNeighbor(part.bit));
			});
	return terrain;
}

Dictionary snapshot(const TileData *in_tile_data) {
	Array bits;
	for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
		const TileSet::CellNeighbor bit = TileSet::CellNeighbor(i);
		bits.push_back(in_tile_data->is_valid_terrain_peering_bit(bit) ? in_tile_data->get_terrain_peering_bit(bit) : -1);
	}
	Dictionary dict;
	dict["terrain_set"] = in_tile_data->get_terrain_set();
	dict["terrain"] = in_tile_data->get_terrain();
	dict["terrain_peering_bits"] = bits;
	return dict;
}

} // namespace TileTerrainPaint

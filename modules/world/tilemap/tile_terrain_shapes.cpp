/**************************************************************************/
/*  tile_terrain_shapes.cpp                                               */

#include "tile_grid.h"

// Terrain outlines. Coordinates are in sixths of the tile size, from its center.
namespace tile_shapes_detail {

struct BitShape {
	TileSet::CellNeighbor bit;
	int point_count;
	Vector2 points[6];
};

static const BitShape SQUARE_CORNERS[] = {
	{ TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_CORNER, 6, { { 0, 3 }, { 3, 3 }, { 3, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } } },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_CORNER, 6, { { 0, 3 }, { -3, 3 }, { -3, 0 }, { -1, 0 }, { -1, 1 }, { 0, 1 } } },
	{ TileSet::CELL_NEIGHBOR_TOP_LEFT_CORNER, 6, { { 0, -3 }, { -3, -3 }, { -3, 0 }, { -1, 0 }, { -1, -1 }, { 0, -1 } } },
	{ TileSet::CELL_NEIGHBOR_TOP_RIGHT_CORNER, 6, { { 0, -3 }, { 3, -3 }, { 3, 0 }, { 1, 0 }, { 1, -1 }, { 0, -1 } } },
};

static const BitShape SQUARE_SIDES[] = {
	{ TileSet::CELL_NEIGHBOR_RIGHT_SIDE, 4, { { 1, -1 }, { 3, -3 }, { 3, 3 }, { 1, 1 } } },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_SIDE, 4, { { -1, 1 }, { -3, 3 }, { 3, 3 }, { 1, 1 } } },
	{ TileSet::CELL_NEIGHBOR_LEFT_SIDE, 4, { { -1, -1 }, { -3, -3 }, { -3, 3 }, { -1, 1 } } },
	{ TileSet::CELL_NEIGHBOR_TOP_SIDE, 4, { { -1, -1 }, { -3, -3 }, { 3, -3 }, { 1, -1 } } },
};

static const BitShape ISOMETRIC_CORNERS_AND_SIDES[] = {
	{ TileSet::CELL_NEIGHBOR_RIGHT_CORNER, 4, { { 1, 0 }, { 2, -1 }, { 3, 0 }, { 2, 1 } } },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, 4, { { 0, 1 }, { 1, 2 }, { 2, 1 }, { 1, 0 } } },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_CORNER, 4, { { 0, 1 }, { -1, 2 }, { 0, 3 }, { 1, 2 } } },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE, 4, { { 0, 1 }, { -1, 2 }, { -2, 1 }, { -1, 0 } } },
	{ TileSet::CELL_NEIGHBOR_LEFT_CORNER, 4, { { -1, 0 }, { -2, -1 }, { -3, 0 }, { -2, 1 } } },
	{ TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE, 4, { { 0, -1 }, { -1, -2 }, { -2, -1 }, { -1, 0 } } },
	{ TileSet::CELL_NEIGHBOR_TOP_CORNER, 4, { { 0, -1 }, { -1, -2 }, { 0, -3 }, { 1, -2 } } },
	{ TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE, 4, { { 0, -1 }, { 1, -2 }, { 2, -1 }, { 1, 0 } } },
};

static const BitShape ISOMETRIC_CORNERS[] = {
	{ TileSet::CELL_NEIGHBOR_RIGHT_CORNER, 6, { { 0.5, -0.5 }, { 1.5, -1.5 }, { 3, 0 }, { 1.5, 1.5 }, { 0.5, 0.5 }, { 1, 0 } } },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_CORNER, 6, { { -0.5, 0.5 }, { -1.5, 1.5 }, { 0, 3 }, { 1.5, 1.5 }, { 0.5, 0.5 }, { 0, 1 } } },
	{ TileSet::CELL_NEIGHBOR_LEFT_CORNER, 6, { { -0.5, -0.5 }, { -1.5, -1.5 }, { -3, 0 }, { -1.5, 1.5 }, { -0.5, 0.5 }, { -1, 0 } } },
	{ TileSet::CELL_NEIGHBOR_TOP_CORNER, 6, { { -0.5, -0.5 }, { -1.5, -1.5 }, { 0, -3 }, { 1.5, -1.5 }, { 0.5, -0.5 }, { 0, -1 } } },
};

static const BitShape ISOMETRIC_SIDES[] = {
	{ TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, 4, { { 1, 0 }, { 3, 0 }, { 0, 3 }, { 0, 1 } } },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE, 4, { { -1, 0 }, { -3, 0 }, { 0, 3 }, { 0, 1 } } },
	{ TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE, 4, { { -1, 0 }, { -3, 0 }, { 0, -3 }, { 0, -1 } } },
	{ TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE, 4, { { 1, 0 }, { 3, 0 }, { 0, -3 }, { 0, -1 } } },
};

Vector<Point2> scaled(const Vector2 *in_points, int in_count, const Vector2 &in_unit) {
	Vector<Point2> polygon;
	polygon.resize(in_count);
	Point2 *out_points = polygon.ptrw();
	for (int i = 0; i < in_count; i++) {
		out_points[i] = in_points[i] * in_unit;
	}
	return polygon;
}

template <int SIZE>
Vector<Point2> from_table(const BitShape (&in_table)[SIZE], TileSet::CellNeighbor in_bit, const Vector2 &in_unit) {
	for (const BitShape &shape : in_table) {
		if (shape.bit == in_bit) {
			return scaled(shape.points, shape.point_count, in_unit);
		}
	}
	return Vector<Point2>();
}

// A square a third of the tile wide. The offset places its top left corner.
Vector<Point2> square_block(const Vector2 &in_offset, const Vector2i &in_tile_size) {
	const Rect2 rect(in_offset * (Vector2(in_tile_size) / 6.0), Vector2(in_tile_size) / 3.0);
	return {
		rect.position,
		Vector2(rect.get_end().x, rect.position.y),
		rect.get_end(),
		Vector2(rect.position.x, rect.get_end().y)
	};
}

// Where the block of each square bit starts. Bits a square lacks stay at the center.
Vector2 square_block_offset(TileSet::CellNeighbor in_bit) {
	switch (in_bit) {
		case TileSet::CELL_NEIGHBOR_RIGHT_SIDE:
			return Vector2(1, -1);
		case TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_CORNER:
			return Vector2(1, 1);
		case TileSet::CELL_NEIGHBOR_BOTTOM_SIDE:
			return Vector2(-1, 1);
		case TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_CORNER:
			return Vector2(-3, 1);
		case TileSet::CELL_NEIGHBOR_LEFT_SIDE:
			return Vector2(-3, -1);
		case TileSet::CELL_NEIGHBOR_TOP_LEFT_CORNER:
			return Vector2(-3, -3);
		case TileSet::CELL_NEIGHBOR_TOP_SIDE:
			return Vector2(-1, -3);
		case TileSet::CELL_NEIGHBOR_TOP_RIGHT_CORNER:
			return Vector2(1, -3);
		default:
			return Vector2();
	}
}

Vector<Point2> square_bit(const Vector2i &in_tile_size, TileSet::TerrainMode in_mode, TileSet::CellNeighbor in_bit) {
	const Vector2 unit = Vector2(in_tile_size) / 6.0;
	switch (in_mode) {
		case TileSet::TERRAIN_MODE_MATCH_CORNERS_AND_SIDES:
			return square_block(square_block_offset(in_bit), in_tile_size);
		case TileSet::TERRAIN_MODE_MATCH_CORNERS:
			return from_table(SQUARE_CORNERS, in_bit, unit);
		default:
			return from_table(SQUARE_SIDES, in_bit, unit);
	}
}

Vector<Point2> isometric_bit(const Vector2i &in_tile_size, TileSet::TerrainMode in_mode, TileSet::CellNeighbor in_bit) {
	const Vector2 unit = Vector2(in_tile_size) / 6.0;
	switch (in_mode) {
		case TileSet::TERRAIN_MODE_MATCH_CORNERS_AND_SIDES:
			return from_table(ISOMETRIC_CORNERS_AND_SIDES, in_bit, unit);
		case TileSet::TERRAIN_MODE_MATCH_CORNERS:
			return from_table(ISOMETRIC_CORNERS, in_bit, unit);
		default:
			return from_table(ISOMETRIC_SIDES, in_bit, unit);
	}
}

/*
 * Half offset squares and hexagons share their outlines. The overlap of the rows
 * sets how much the slanted sides cut off.
 */
double row_overlap(TileSet::TileShape in_shape) {
	return in_shape == TileSet::TILE_SHAPE_HEXAGON ? 0.25 : 0.0;
}

// A run of points on the outline, wrapping at its end.
struct BitRun {
	TileSet::CellNeighbor bit;
	int start;
	int count;
};

static const BitRun HALF_OFFSET_CORNERS_AND_SIDES[] = {
	{ TileSet::CELL_NEIGHBOR_RIGHT_SIDE, 17, 2 },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_CORNER, 0, 3 },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, 2, 2 },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_CORNER, 3, 3 },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE, 5, 2 },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_CORNER, 6, 3 },
	{ TileSet::CELL_NEIGHBOR_LEFT_SIDE, 8, 2 },
	{ TileSet::CELL_NEIGHBOR_TOP_LEFT_CORNER, 9, 3 },
	{ TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE, 11, 2 },
	{ TileSet::CELL_NEIGHBOR_TOP_CORNER, 12, 3 },
	{ TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE, 14, 2 },
	{ TileSet::CELL_NEIGHBOR_TOP_RIGHT_CORNER, 15, 3 },
};

static const BitRun HALF_OFFSET_CORNERS[] = {
	{ TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_CORNER, 0, 3 },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_CORNER, 2, 3 },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_CORNER, 4, 3 },
	{ TileSet::CELL_NEIGHBOR_TOP_LEFT_CORNER, 6, 3 },
	{ TileSet::CELL_NEIGHBOR_TOP_CORNER, 8, 3 },
	{ TileSet::CELL_NEIGHBOR_TOP_RIGHT_CORNER, 10, 3 },
};

static const BitRun HALF_OFFSET_SIDES[] = {
	{ TileSet::CELL_NEIGHBOR_RIGHT_SIDE, 5, 2 },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, 0, 2 },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE, 1, 2 },
	{ TileSet::CELL_NEIGHBOR_LEFT_SIDE, 2, 2 },
	{ TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE, 3, 2 },
	{ TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE, 4, 2 },
};

// The outline for a horizontal offset axis. The second half mirrors the first through the center.
Vector<Vector2> half_offset_ring(TileSet::TerrainMode in_mode, double in_overlap) {
	const double side = 3.0 * (1.0 - in_overlap * 2.0);
	const double shoulder = 3.0 * (1.0 - (in_overlap * 2.0) * 2.0 / 3.0);
	const double tip = 3.0 - in_overlap * 2.0;
	Vector<Vector2> ring;
	switch (in_mode) {
		case TileSet::TERRAIN_MODE_MATCH_CORNERS_AND_SIDES:
			ring = { Vector2(3, side / 2.0), Vector2(3, side), Vector2(2, shoulder), Vector2(1, tip), Vector2(0, 3), Vector2(-1, tip), Vector2(-2, shoulder), Vector2(-3, side), Vector2(-3, side / 2.0) };
			break;
		case TileSet::TERRAIN_MODE_MATCH_CORNERS:
			ring = { Vector2(3, 0), Vector2(3, side), Vector2(1.5, (side + 3.0) / 2.0), Vector2(0, 3), Vector2(-1.5, (side + 3.0) / 2.0), Vector2(-3, side) };
			break;
		default:
			ring = { Vector2(3, side), Vector2(0, 3), Vector2(-3, side) };
			break;
	}
	const int half = ring.size();
	for (int i = 0; i < half; i++) {
		ring.push_back(Vector2() - ring[i]);
	}
	return ring;
}

template <int SIZE>
const BitRun *find_run(const BitRun (&in_table)[SIZE], int in_bit) {
	for (const BitRun &run : in_table) {
		if (run.bit == in_bit) {
			return &run;
		}
	}
	return nullptr;
}

const BitRun *find_half_offset_run(TileSet::TerrainMode in_mode, int in_bit) {
	switch (in_mode) {
		case TileSet::TERRAIN_MODE_MATCH_CORNERS_AND_SIDES:
			return find_run(HALF_OFFSET_CORNERS_AND_SIDES, in_bit);
		case TileSet::TERRAIN_MODE_MATCH_CORNERS:
			return find_run(HALF_OFFSET_CORNERS, in_bit);
		default:
			return find_run(HALF_OFFSET_SIDES, in_bit);
	}
}

// A vertical offset axis mirrors the bit, to look it up, and the points.
Vector<Point2> half_offset_bit(const TileGrid &in_grid, TileSet::TerrainMode in_mode, TileSet::CellNeighbor in_bit) {
	const bool vertical = in_grid.axis == TileSet::TILE_OFFSET_AXIS_VERTICAL;
	int bit = int(in_bit);
	if (vertical && bit >= 0 && bit < TileSet::CELL_NEIGHBOR_MAX) {
		bit = (2 - bit / 2 + 8) % 8 * 2 + bit % 2;
	}
	const BitRun *run = find_half_offset_run(in_mode, bit);
	if (!run) {
		return Vector<Point2>();
	}

	const Vector<Vector2> ring = half_offset_ring(in_mode, row_overlap(in_grid.shape));
	const Vector2 unit = Vector2(in_grid.tile_size) / 6.0;
	Vector<Point2> polygon;
	for (int i = 0; i < run->count; i++) {
		const Vector2 point = ring[(run->start + i) % ring.size()];
		polygon.push_back((vertical ? Vector2(point.y, point.x) : point) * unit);
	}
	// The inner edge is the outer one at a third of the size.
	for (int i = run->count - 1; i >= 0; i--) {
		polygon.push_back(polygon[i] / 3.0);
	}
	return polygon;
}

Vector<Point2> half_offset_center(const TileGrid &in_grid) {
	const double overlap = row_overlap(in_grid.shape);
	const double near_edge = 1.0 - overlap * 2.0;
	const double far_edge = -1.0 + overlap * 2.0;
	const Vector2 horizontal[6] = { Vector2(1, near_edge), Vector2(0, 1), Vector2(-1, near_edge), Vector2(-1, far_edge), Vector2(0, -1), Vector2(1, far_edge) };
	const bool vertical = in_grid.axis == TileSet::TILE_OFFSET_AXIS_VERTICAL;
	const Vector2 unit = Vector2(in_grid.tile_size) / 6.0;
	Vector<Point2> polygon;
	for (int i = 0; i < 6; i++) {
		// The mirrored outline starts one point later, at the right.
		const Vector2 point = vertical ? Vector2(horizontal[(i + 1) % 6].y, horizontal[(i + 1) % 6].x) : horizontal[i];
		polygon.push_back(point * unit);
	}
	return polygon;
}

} // namespace tile_shapes_detail

Vector<Point2> TileGrid::terrain_polygon() const {
	switch (shape) {
		case TileSet::TILE_SHAPE_SQUARE:
			return tile_shapes_detail::square_block(Vector2(-1, -1), tile_size);
		case TileSet::TILE_SHAPE_ISOMETRIC: {
			static const Vector2 diamond[4] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
			return tile_shapes_detail::scaled(diamond, 4, Vector2(tile_size) / 6.0);
		}
		default:
			return tile_shapes_detail::half_offset_center(*this);
	}
}

Vector<Point2> TileGrid::peering_bit_polygon(TileSet::TerrainMode in_mode, TileSet::CellNeighbor in_bit) const {
	switch (shape) {
		case TileSet::TILE_SHAPE_SQUARE:
			return tile_shapes_detail::square_bit(tile_size, in_mode, in_bit);
		case TileSet::TILE_SHAPE_ISOMETRIC:
			return tile_shapes_detail::isometric_bit(tile_size, in_mode, in_bit);
		default:
			return tile_shapes_detail::half_offset_bit(*this, in_mode, in_bit);
	}
}

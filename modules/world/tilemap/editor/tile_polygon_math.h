/**************************************************************************/
/*  tile_polygon_math.h                                                   */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/vector.h"
#include "core/math/rect2.h"
#include "core/math/transform_planar.h"

// The geometry behind the tile polygon editor. Nothing here touches the UI.
namespace TilePolygonMath {

enum class Turn {
	RIGHT,
	LEFT,
	FLIP_HORIZONTALLY,
	FLIP_VERTICALLY,
};

// A vertex or an edge of a polygon, found by its polygon and index. `point` is only set for edges.
struct Hit {
	int polygon = -1;
	int index = -1;
	Point2 point;

	[[nodiscard]] bool found() const { return polygon >= 0; }
};

struct Snap {
	Point2 point;
	float distance = 0.0f;
};

// Each point multiplied by the size, which turns a unit tile outline into the tile's pixels.
[[nodiscard]] Vector<Point2> scaled(const Vector<Point2> &in_polygon, const Size2 &in_size);

[[nodiscard]] Point2 turned(const Point2 &in_point, Turn in_turn);
[[nodiscard]] Vector<Point2> turned(const Vector<Point2> &in_polygon, Turn in_turn);

// Moves the point onto the closest vertex of the shape within `in_reach`. Without a vertex it moves
// onto the closest point of an edge within reach. Only moves closer than `in_best_distance`.
[[nodiscard]] Snap snap_to_shape(const Point2 &in_point, const Vector<Point2> &in_shape, float in_reach, float in_best_distance);

[[nodiscard]] Point2 snapped_to_grid(const Point2 &in_point, const Size2 &in_tile_size, double in_divisions);

// The vertex closest to a position on screen, if one is within the radius.
[[nodiscard]] Hit nearest_vertex(const LocalVector<Vector<Point2>> &in_polygons, const Point2 &in_position, const Transform2D &in_xform, real_t in_radius);

// The edge point closest to a position on screen. The radius shrinks with the zoom.
[[nodiscard]] Hit nearest_edge_point(const LocalVector<Vector<Point2>> &in_polygons, const Point2 &in_position, const Transform2D &in_xform, real_t in_radius, float in_zoom);

} // namespace TilePolygonMath

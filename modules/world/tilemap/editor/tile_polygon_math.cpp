/**************************************************************************/
/*  tile_polygon_math.cpp                                                 */

#include "tile_polygon_math.h"

#include "core/math/geometry_planar.h"

namespace TilePolygonMath {

Vector<Point2> scaled(const Vector<Point2> &in_polygon, const Size2 &in_size) {
	Vector<Point2> result = in_polygon;
	for (int i = 0; i < result.size(); i++) {
		result.write[i] = result[i] * in_size;
	}
	return result;
}

Point2 turned(const Point2 &in_point, Turn in_turn) {
	switch (in_turn) {
		case Turn::RIGHT:
			return Point2(-in_point.y, in_point.x);
		case Turn::LEFT:
			return Point2(in_point.y, -in_point.x);
		case Turn::FLIP_HORIZONTALLY:
			return Point2(-in_point.x, in_point.y);
		case Turn::FLIP_VERTICALLY:
			return Point2(in_point.x, -in_point.y);
	}
	return in_point;
}

Vector<Point2> turned(const Vector<Point2> &in_polygon, Turn in_turn) {
	Vector<Point2> result = in_polygon;
	for (int i = 0; i < result.size(); i++) {
		result.write[i] = turned(result[i], in_turn);
	}
	return result;
}

Snap snap_to_shape(const Point2 &in_point, const Vector<Point2> &in_shape, float in_reach, float in_best_distance) {
	Snap best = { in_point, in_best_distance };
	const int count = in_shape.size();
	bool on_vertex = false;
	for (int i = 0; i < count; i++) {
		const float distance = in_point.distance_to(in_shape[i]);
		if (distance < in_reach && distance < best.distance) {
			best = { in_shape[i], distance };
			on_vertex = true;
		}
	}
	for (int i = 0; i < count && !on_vertex; i++) {
		const Point2 on_edge = Geometry2D::get_closest_point_to_segment(in_point, in_shape[i], in_shape[(i + 1) % count]);
		const float distance = in_point.distance_to(on_edge);
		if (distance < in_reach && distance < best.distance) {
			best = { on_edge, distance };
		}
	}
	return best;
}

Point2 snapped_to_grid(const Point2 &in_point, const Size2 &in_tile_size, double in_divisions) {
	const Vector2 half = in_tile_size / 2;
	return (in_point + half).snapped(in_tile_size / in_divisions) - half;
}

Hit nearest_vertex(const LocalVector<Vector<Point2>> &in_polygons, const Point2 &in_position, const Transform2D &in_xform, real_t in_radius) {
	Hit hit;
	real_t closest = in_radius + 1.0f;
	for (unsigned int i = 0; i < in_polygons.size(); i++) {
		const Vector<Point2> &polygon = in_polygons[i];
		for (int j = 0; j < polygon.size(); j++) {
			const real_t distance = in_position.distance_to(in_xform.xform(polygon[j]));
			if (distance < in_radius && distance < closest) {
				hit.polygon = i;
				hit.index = j;
				closest = distance;
			}
		}
	}
	return hit;
}

Hit nearest_edge_point(const LocalVector<Vector<Point2>> &in_polygons, const Point2 &in_position, const Transform2D &in_xform, real_t in_radius, float in_zoom) {
	const Point2 point = in_xform.affine_inverse().xform(in_position);
	Hit hit;
	float closest = in_radius * 2.0;
	for (unsigned int i = 0; i < in_polygons.size(); i++) {
		const Vector<Point2> &polygon = in_polygons[i];
		const int count = polygon.size();
		for (int j = 0; j < count; j++) {
			const Point2 on_edge = Geometry2D::get_closest_point_to_segment(point, polygon[j], polygon[(j + 1) % count]);
			const float distance = on_edge.distance_to(point);
			if (distance < in_radius / in_zoom && distance < closest) {
				hit.polygon = i;
				hit.index = j;
				hit.point = on_edge;
				closest = distance;
			}
		}
	}
	return hit;
}

} // namespace TilePolygonMath

/**************************************************************************/
/*  test_tile_polygon_math.h                                              */

#pragma once

#include "tests/test_macros.h"

#ifdef TOOLS_ENABLED

#include "../editor/tile_polygon_math.h"

namespace TestTilePolygonMath {

static Vector<Point2> unit_square() {
	Vector<Point2> square;
	square.push_back(Point2(0, 0));
	square.push_back(Point2(1, 0));
	square.push_back(Point2(1, 1));
	square.push_back(Point2(0, 1));
	return square;
}

TEST_CASE("[TilePolygonMath] A unit outline scales to the tile size") {
	const Vector<Point2> result = TilePolygonMath::scaled(unit_square(), Size2(16, 8));
	CHECK(result[2] == Point2(16, 8));
	CHECK(result[1] == Point2(16, 0));
}

TEST_CASE("[TilePolygonMath] Each turn moves a point as the editor buttons say") {
	const Point2 point(2, 3);
	CHECK(TilePolygonMath::turned(point, TilePolygonMath::Turn::RIGHT) == Point2(-3, 2));
	CHECK(TilePolygonMath::turned(point, TilePolygonMath::Turn::LEFT) == Point2(3, -2));
	CHECK(TilePolygonMath::turned(point, TilePolygonMath::Turn::FLIP_HORIZONTALLY) == Point2(-2, 3));
	CHECK(TilePolygonMath::turned(point, TilePolygonMath::Turn::FLIP_VERTICALLY) == Point2(2, -3));
}

TEST_CASE("[TilePolygonMath] Four right turns bring a polygon back") {
	Vector<Point2> polygon = unit_square();
	for (int i = 0; i < 4; i++) {
		polygon = TilePolygonMath::turned(polygon, TilePolygonMath::Turn::RIGHT);
	}
	CHECK(polygon == unit_square());
}

TEST_CASE("[TilePolygonMath] Snapping prefers a vertex over an edge") {
	const TilePolygonMath::Snap snap = TilePolygonMath::snap_to_shape(Point2(0.9f, 0.1f), unit_square(), 0.5f, 100.0f);
	CHECK(snap.point == Point2(1, 0));
}

TEST_CASE("[TilePolygonMath] Snapping falls back to an edge when no vertex is in reach") {
	const TilePolygonMath::Snap snap = TilePolygonMath::snap_to_shape(Point2(0.5f, 0.1f), unit_square(), 0.3f, 100.0f);
	CHECK(snap.point == Point2(0.5f, 0));
}

TEST_CASE("[TilePolygonMath] Snapping leaves a far point alone") {
	const TilePolygonMath::Snap snap = TilePolygonMath::snap_to_shape(Point2(5, 5), unit_square(), 0.5f, 100.0f);
	CHECK(snap.point == Point2(5, 5));
	CHECK(snap.distance == 100.0f);
}

TEST_CASE("[TilePolygonMath] The grid snap keeps the tile center as the origin") {
	const Point2 snapped = TilePolygonMath::snapped_to_grid(Point2(1, 1), Size2(16, 16), 2.0);
	CHECK(snapped == Point2(0, 0));
	CHECK(TilePolygonMath::snapped_to_grid(Point2(-8, -8), Size2(16, 16), 1.0) == Point2(-8, -8));
}

TEST_CASE("[TilePolygonMath] The nearest vertex is found by screen position") {
	LocalVector<Vector<Point2>> polygons;
	polygons.push_back(unit_square());
	Transform2D xform;
	xform.scale_basis(Size2(10, 10));

	const TilePolygonMath::Hit hit = TilePolygonMath::nearest_vertex(polygons, Point2(9, 1), xform, 5);
	CHECK(hit.found());
	CHECK(hit.polygon == 0);
	CHECK(hit.index == 1);
	CHECK_FALSE(TilePolygonMath::nearest_vertex(polygons, Point2(50, 50), xform, 5).found());
}

TEST_CASE("[TilePolygonMath] The nearest edge point shrinks its reach with the zoom") {
	LocalVector<Vector<Point2>> polygons;
	polygons.push_back(unit_square());
	const Transform2D xform;

	const TilePolygonMath::Hit near_hit = TilePolygonMath::nearest_edge_point(polygons, Point2(0.5f, 0.05f), xform, 0.5f, 1.0f);
	CHECK(near_hit.found());
	CHECK(near_hit.index == 0);
	CHECK(near_hit.point == Point2(0.5f, 0));
	CHECK_FALSE(TilePolygonMath::nearest_edge_point(polygons, Point2(0.5f, 0.05f), xform, 0.5f, 20.0f).found());
}

} // namespace TestTilePolygonMath

#endif // TOOLS_ENABLED

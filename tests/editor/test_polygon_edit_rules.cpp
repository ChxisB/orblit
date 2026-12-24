/**************************************************************************/
/*  test_polygon_edit_rules.cpp                                           */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_polygon_edit_rules)

#ifdef TOOLS_ENABLED

#include "editor/scene/planar/polygon_edit_rules.h"

namespace TestPolygonEditRules {

using namespace PolygonEditRules;

static Vector<Vector2> make_points(std::initializer_list<Vector2> in_list) {
	Vector<Vector2> points;
	for (const Vector2 &point : in_list) {
		points.push_back(point);
	}
	return points;
}

static Vector<int> make_indices(std::initializer_list<int> in_list) {
	Vector<int> indices;
	for (const int index : in_list) {
		indices.push_back(index);
	}
	return indices;
}

TEST_CASE("[Editor][PolygonEditRules] The canvas transform scrolls and zooms") {
	CanvasView view;
	view.offset = Vector2(10, 20);
	view.zoom = 2.0;
	const Transform2D xform = view.get_transform();
	CHECK(xform.xform(Vector2(10, 20)) == Vector2(0, 0));
	CHECK(xform.xform(Vector2(11, 22)) == Vector2(2, 4));
}

TEST_CASE("[Editor][PolygonEditRules] Snapping is off by default") {
	SnapGrid grid;
	grid.step = Vector2(8, 8);
	CHECK(snap_point(Vector2(10, 13), grid, CanvasView()) == Vector2(10, 13));
}

TEST_CASE("[Editor][PolygonEditRules] Snapping follows the zoom and the scroll") {
	SnapGrid grid;
	grid.enabled = true;
	grid.step = Vector2(8, 8);

	CanvasView view;
	CHECK(snap_point(Vector2(10, 13), grid, view) == Vector2(8, 16));

	// At zoom 2 a cell is 16 pixels wide.
	view.zoom = 2.0;
	CHECK(snap_point(Vector2(10, 13), grid, view) == Vector2(16, 16));

	// A grid offset moves the lines.
	grid.offset = Vector2(4, 4);
	view.zoom = 1.0;
	CHECK(snap_point(Vector2(10, 13), grid, view) == Vector2(12, 12));
}

TEST_CASE("[Editor][PolygonEditRules] The grab search picks the nearest point from the end") {
	const Vector<Vector2> points = make_points({ Vector2(10, 10), Vector2(50, 50), Vector2(52, 50) });
	CHECK(find_grab_point(points, Transform2D(), Vector2(51, 50), 8) == 2);
	CHECK(find_grab_point(points, Transform2D(), Vector2(10, 12), 8) == 0);
	CHECK(find_grab_point(points, Transform2D(), Vector2(300, 300), 8) == -1);
}

TEST_CASE("[Editor][PolygonEditRules] The grab search keeps the closest of several points in reach") {
	// Both points are more than 8 pixels away, so the search goes on after the first hit.
	const Vector<Vector2> points = make_points({ Vector2(10, 0), Vector2(15, 0) });
	CHECK(find_grab_point(points, Transform2D(), Vector2(0, 0), 20) == 0);
}

TEST_CASE("[Editor][PolygonEditRules] The grab search stops at the lowest index") {
	const Vector<Vector2> points = make_points({ Vector2(10, 10), Vector2(50, 50) });
	CHECK(find_grab_point(points, Transform2D(), Vector2(10, 10), 8, 1) == -1);
	CHECK(find_grab_point(points, Transform2D(), Vector2(50, 50), 8, 1) == 1);
}

TEST_CASE("[Editor][PolygonEditRules] The grab search measures in canvas pixels") {
	Transform2D xform;
	xform.scale_basis(Vector2(2, 2));
	const Vector<Vector2> points = make_points({ Vector2(10, 10) });
	CHECK(find_grab_point(points, xform, Vector2(20, 22), 8) == 0);
	CHECK(find_grab_point(points, xform, Vector2(10, 12), 8) == -1);
}

TEST_CASE("[Editor][PolygonEditRules] A handle shrinks as the zoom grows") {
	CHECK(is_on_handle(Vector2(3, 0), Vector2(), 2.0));
	CHECK_FALSE(is_on_handle(Vector2(5, 0), Vector2(), 2.0));
	CHECK(is_on_handle(Vector2(5, 0), Vector2(), 1.0));
	CHECK_FALSE(is_on_handle(Vector2(8, 0), Vector2(), 1.0));
}

TEST_CASE("[Editor][PolygonEditRules] The hovered point is the last one under the pointer") {
	const Vector<Vector2> points = make_points({ Vector2(0, 0), Vector2(1, 0), Vector2(100, 0) });
	CHECK(find_hovered_point(points, Vector2(0.5, 0), 1.0) == 1);
	CHECK(find_hovered_point(points, Vector2(100, 3), 1.0) == 2);
	CHECK(find_hovered_point(points, Vector2(50, 50), 1.0) == -1);
	CHECK(find_hovered_point(Vector<Vector2>(), Vector2(), 1.0) == -1);
}

TEST_CASE("[Editor][PolygonEditRules] A new vertex grows the UV and the colors only when they are used") {
	VertexData plain;
	plain.polygon = make_points({ Vector2(0, 0) });
	append_vertex(plain, Vector2(5, 5));
	CHECK(plain.polygon.size() == 2);
	CHECK(plain.uv.is_empty());
	CHECK(plain.colors.is_empty());

	VertexData full;
	full.polygon = make_points({ Vector2(0, 0) });
	full.uv = make_points({ Vector2(1, 1) });
	full.colors.push_back(Color(0.5, 0.5, 0.5));
	append_vertex(full, Vector2(5, 5));
	CHECK(full.polygon[1] == Vector2(5, 5));
	CHECK(full.uv[1] == Vector2(5, 5));
	CHECK(full.colors.size() == 2);
	CHECK(full.colors[1] == Color(1, 1, 1));
}

TEST_CASE("[Editor][PolygonEditRules] Removing a vertex shrinks the UV and the colors only when they are used") {
	VertexData data;
	data.polygon = make_points({ Vector2(0, 0), Vector2(1, 1), Vector2(2, 2) });
	data.uv = make_points({ Vector2(0, 0), Vector2(10, 10), Vector2(20, 20) });
	remove_vertex(data, 1);
	REQUIRE(data.polygon.size() == 2);
	CHECK(data.polygon[1] == Vector2(2, 2));
	REQUIRE(data.uv.size() == 2);
	CHECK(data.uv[1] == Vector2(20, 20));
	CHECK(data.colors.is_empty());
}

TEST_CASE("[Editor][PolygonEditRules] Removing a vertex drops its polygons and renumbers the rest") {
	Array polygons;
	polygons.push_back(make_indices({ 0, 1, 2 }));
	polygons.push_back(make_indices({ 1, 2, 3 }));
	polygons.push_back(make_indices({ 2, 3, 4 }));
	polygons.push_back(make_indices({ 0, 2, 0 }));

	const Array result = get_polygons_without_vertex(polygons, 1);
	REQUIRE(result.size() == 2);
	CHECK(Vector<int>(result[0]) == make_indices({ 1, 2, 3 }));
	CHECK(Vector<int>(result[1]) == make_indices({ 0, 1, 0 }));

	// The input is not changed, because the array is shared.
	CHECK(polygons.size() == 4);
	CHECK(Vector<int>(polygons[2]) == make_indices({ 2, 3, 4 }));
}

TEST_CASE("[Editor][PolygonEditRules] The polygon under a point is found, and the last one wins") {
	const Vector<Vector2> points = make_points({ Vector2(0, 0), Vector2(10, 0), Vector2(10, 10), Vector2(0, 10), Vector2(5, 5) });
	Array polygons;
	polygons.push_back(make_indices({ 0, 1, 2, 3 }));
	polygons.push_back(make_indices({ 0, 1, 4 }));

	Transform2D xform;
	xform.scale_basis(Vector2(2, 2));
	// (10, 3) in canvas pixels is (5, 1.5) in polygon space: inside both.
	CHECK(find_polygon_at(polygons, points, xform, Vector2(10, 3)) == 1);
	// (10, 15) is (5, 7.5): only inside the square.
	CHECK(find_polygon_at(polygons, points, xform, Vector2(10, 15)) == 0);
	CHECK(find_polygon_at(polygons, points, xform, Vector2(100, 100)) == -1);
	CHECK(find_polygon_at(Array(), points, xform, Vector2(10, 3)) == -1);
}

TEST_CASE("[Editor][PolygonEditRules] A polygon index outside of the points counts as the origin") {
	const Vector<Vector2> points = make_points({ Vector2(10, 0), Vector2(10, 10) });
	Array polygons;
	polygons.push_back(make_indices({ 0, 1, 9 }));
	// The third corner is the origin, so the triangle covers (8, 2).
	CHECK(find_polygon_at(polygons, points, Transform2D(), Vector2(8, 2)) == 0);
}

TEST_CASE("[Editor][PolygonEditRules] Points move, rotate and scale around a center") {
	const Vector<Vector2> points = make_points({ Vector2(1, 0), Vector2(3, 2) });
	CHECK(get_center(points) == Vector2(2, 1));

	const Vector<Vector2> moved = move_points(points, Vector2(5, -1));
	CHECK(moved[0] == Vector2(6, -1));
	CHECK(moved[1] == Vector2(8, 1));

	const Vector<Vector2> rotated = rotate_points(make_points({ Vector2(1, 0) }), Vector2(), Math::PI / 2);
	CHECK(rotated[0].is_equal_approx(Vector2(0, 1)));

	const Vector<Vector2> scaled = scale_points(points, Vector2(1, 0), 2.0);
	CHECK(scaled[0] == Vector2(1, 0));
	CHECK(scaled[1] == Vector2(5, 4));
}

TEST_CASE("[Editor][PolygonEditRules] A drag turns into an angle and a scale") {
	CHECK(get_drag_angle(Vector2(10, 0), Vector2(0, 10), Vector2()) == doctest::Approx(Math::PI / 2));

	real_t scale = 0;
	CHECK(get_drag_scale(Vector2(10, 0), Vector2(20, 0), Vector2(), scale));
	CHECK(scale == doctest::Approx(2.0));

	// Too close to the center to tell a direction.
	CHECK_FALSE(get_drag_scale(Vector2(1, 0), Vector2(20, 0), Vector2(), scale));
}

TEST_CASE("[Editor][PolygonEditRules] The brush sets the weights under it and clamps them") {
	Vector<float> weights;
	weights.push_back(0.5);
	weights.push_back(0.5);
	weights.push_back(0.5);
	Vector<float> start;
	start.push_back(0.2);
	start.push_back(0.2);
	start.push_back(0.2);
	const Vector<Vector2> points = make_points({ Vector2(0, 0), Vector2(10, 0), Vector2(100, 0) });

	paint_weights(weights, start, points, Transform2D(), Vector2(), 15, 0.5);
	CHECK(weights[0] == doctest::Approx(0.7));
	CHECK(weights[1] == doctest::Approx(0.7));
	CHECK(weights[2] == doctest::Approx(0.5));

	paint_weights(weights, start, points, Transform2D(), Vector2(), 15, 2.0);
	CHECK(weights[0] == doctest::Approx(1.0));
	paint_weights(weights, start, points, Transform2D(), Vector2(), 15, -2.0);
	CHECK(weights[0] == doctest::Approx(0.0));
	CHECK(weights[2] == doctest::Approx(0.5));
}

TEST_CASE("[Editor][PolygonEditRules] Synced bones keep the weights of the last matching entry") {
	const EntityPath path_a("Bone_a");
	const EntityPath path_b("Bone_b");
	Vector<float> first;
	first.push_back(1);
	first.push_back(2);
	first.push_back(3);
	Vector<float> second;
	second.push_back(7);
	second.push_back(8);
	second.push_back(9);
	Vector<float> short_weights;
	short_weights.push_back(4);
	short_weights.push_back(5);

	Array previous;
	previous.push_back(path_a);
	previous.push_back(first);
	previous.push_back(path_b);
	previous.push_back(short_weights);
	previous.push_back(path_a);
	previous.push_back(second);

	CHECK(get_synced_weights(previous, path_a, 3) == second);
	// The weights of bone b have the wrong count, so the bone starts with zeros.
	const Vector<float> zeros = get_synced_weights(previous, path_b, 3);
	REQUIRE(zeros.size() == 3);
	CHECK(zeros[0] == 0.0f);
	CHECK(zeros[2] == 0.0f);
	CHECK(get_synced_weights(Array(), path_a, 2).size() == 2);
}

TEST_CASE("[Editor][PolygonEditRules] The scroll area covers the texture and the points") {
	const ContentBounds bounds = get_content_bounds(Vector2(100, 50), make_points({ Vector2(-10, 5), Vector2(120, 70) }));
	CHECK(bounds.min == Vector2(-10, 0));
	CHECK(bounds.max == Vector2(120, 70));

	const ContentBounds empty = get_content_bounds(Vector2(), Vector<Vector2>());
	CHECK(empty.min == Vector2());
	CHECK(empty.max == Vector2());
}

TEST_CASE("[Editor][PolygonEditRules] The fit zoom is limited by the tighter side") {
	CHECK(get_fit_zoom(Vector2(250, 150), Vector2(100, 50), 50) == doctest::Approx(2.0));
	CHECK(get_fit_zoom(Vector2(250, 250), Vector2(100, 50), 50) == doctest::Approx(2.0));
	CHECK(get_fit_zoom(Vector2(1050, 250), Vector2(100, 100), 50) == doctest::Approx(2.0));
}

TEST_CASE("[Editor][PolygonEditRules] A locked point keeps the axis it moved further on") {
	const Vector2 anchor(10, 10);
	CHECK(lock_to_axis(Vector2(30, 15), anchor) == Vector2(30, 10));
	CHECK(lock_to_axis(Vector2(5, -20), anchor) == Vector2(10, -20));
	CHECK(lock_to_axis(Vector2(20, 20), anchor) == Vector2(10, 20));
}

} //namespace TestPolygonEditRules

#endif // TOOLS_ENABLED

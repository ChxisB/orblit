/**************************************************************************/
/*  convex_polygon_shape_planar.cpp                                           */

#include "convex_polygon_shape_planar.h"

#include "core/math/geometry_planar.h"
#include "core/object/class_registry.h"
#include "systems/physics_planar/physics_system_planar.h"
#include "systems/rendering/rendering_system.h"

bool ConvexPolygonShape2D::_edit_is_selected_on_click(const Point2 &in_point, double in_tolerance) const {
	return Geometry2D::is_point_in_polygon(in_point, points);
}

#ifdef DEBUG_ENABLED
// Check if point p3 is to the left of [p1, p2] segment or on it.
bool left_test(const Vector2 &p1, const Vector2 &p2, const Vector2 &p3) {
	Vector2 p12 = p2 - p1;
	Vector2 p13 = p3 - p1;
	// If the value of the cross product is positive or zero; p3 is to the left or on the segment, respectively.
	return p12.cross(p13) >= 0;
}

bool is_convex(const Vector<Vector2> &in_points_arg) {
	// Pre-condition: Polygon is in counter-clockwise order.
	int polygon_size = in_points_arg.size();
	for (int i = 0; i < polygon_size && polygon_size > 3; i++) {
		int j = (i + 1) % polygon_size;
		int k = (j + 1) % polygon_size;
		// If any consecutive three points fail left-test, then there is a concavity.
		if (!left_test(in_points_arg[i], in_points_arg[j], in_points_arg[k])) {
			return false;
		}
	}

	return true;
}
#endif

void ConvexPolygonShape2D::_update_shape() {
	Vector<Vector2> final_points = points;
	if (Geometry2D::is_polygon_clockwise(final_points)) { //needs to be counter clockwise
		final_points.reverse();
	}
#ifdef DEBUG_ENABLED
	if (!is_convex(final_points)) {
		PRINT_WARNING("Concave polygon is assigned to ConvexPolygonShape2D.");
	}
#endif
	PhysicsSystem2D::get_singleton()->shape_set_data(get_rid(), final_points);
	emit_changed();
}

void ConvexPolygonShape2D::set_point_cloud(const Vector<Vector2> &in_points_arg) {
	Vector<Point2> hull = Geometry2D::convex_hull(in_points_arg);
	RETURN_IF(hull.size() < 3);
	set_points(hull);
}

void ConvexPolygonShape2D::set_points(const Vector<Vector2> &in_points_arg) {
	points = in_points_arg;

	_update_shape();
}

Vector<Vector2> ConvexPolygonShape2D::get_points() const {
	return points;
}

void ConvexPolygonShape2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_point_cloud", "point_cloud"), &ConvexPolygonShape2D::set_point_cloud);
	ClassRegistry::bind_method(D_METHOD("set_points", "points"), &ConvexPolygonShape2D::set_points);
	ClassRegistry::bind_method(D_METHOD("get_points"), &ConvexPolygonShape2D::get_points);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR2_ARRAY, "points"), "set_points", "get_points");
}

void ConvexPolygonShape2D::draw(const RID &in_to_rid, const Color &in_color) {
	if (points.size() < 3) {
		return;
	}

	Vector<Color> col = { in_color };
	RenderingSystem::get_singleton()->canvas_item_add_polygon(in_to_rid, points, col);

	if (is_collision_outline_enabled()) {
		col = { Color(in_color, 1.0) };
		RenderingSystem::get_singleton()->canvas_item_add_polyline(in_to_rid, points, col);
		// Draw the last segment.
		RenderingSystem::get_singleton()->canvas_item_add_line(in_to_rid, points[points.size() - 1], points[0], Color(in_color, 1.0));
	}
}

Rect2 ConvexPolygonShape2D::get_rect() const {
	Rect2 rect;
	for (int i = 0; i < points.size(); i++) {
		if (i == 0) {
			rect.position = points[i];
		} else {
			rect.expand_to(points[i]);
		}
	}

	return rect;
}

real_t ConvexPolygonShape2D::get_enclosing_radius() const {
	real_t r = 0.0;
	for (int i(0); i < get_points().size(); i++) {
		r = MAX(get_points()[i].length_squared(), r);
	}
	return Math::sqrt(r);
}

ConvexPolygonShape2D::ConvexPolygonShape2D() :
		Shape2D(PhysicsSystem2D::get_singleton()->convex_polygon_shape_create()) {
}

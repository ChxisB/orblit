/**************************************************************************/
/*  concave_polygon_shape_planar.cpp                                          */

#include "concave_polygon_shape_planar.h"

#include "core/math/geometry_planar.h"
#include "core/object/class_registry.h"
#include "systems/physics_planar/physics_system_planar.h"
#include "systems/rendering/rendering_system.h"

bool ConcavePolygonShape2D::_edit_is_selected_on_click(const Point2 &in_point, double in_tolerance) const {
	Vector<Vector2> s = get_segments();
	int len = s.size();
	if (len == 0 || (len % 2) == 1) {
		return false;
	}

	const Vector2 *r = s.ptr();
	for (int i = 0; i < len; i += 2) {
		Vector2 closest = Geometry2D::get_closest_point_to_segment(in_point, r[i], r[i + 1]);
		if (in_point.distance_to(closest) < in_tolerance) {
			return true;
		}
	}

	return false;
}

void ConcavePolygonShape2D::set_segments(const Vector<Vector2> &in_segments) {
	PhysicsSystem2D::get_singleton()->shape_set_data(get_rid(), in_segments);
	emit_changed();
}

Vector<Vector2> ConcavePolygonShape2D::get_segments() const {
	return PhysicsSystem2D::get_singleton()->shape_get_data(get_rid());
}

void ConcavePolygonShape2D::draw(const RID &in_to_rid, const Color &in_color) {
	Vector<Vector2> s = get_segments();
	int len = s.size();
	if (len == 0 || (len % 2) == 1) {
		return;
	}

	const Vector2 *r = s.ptr();
	for (int i = 0; i < len; i += 2) {
		RenderingSystem::get_singleton()->canvas_item_add_line(in_to_rid, r[i], r[i + 1], in_color, 2);
	}
}

Rect2 ConcavePolygonShape2D::get_rect() const {
	Vector<Vector2> s = get_segments();
	int len = s.size();
	if (len == 0) {
		return Rect2();
	}

	Rect2 rect;

	const Vector2 *r = s.ptr();
	for (int i = 0; i < len; i++) {
		if (i == 0) {
			rect.position = r[i];
		} else {
			rect.expand_to(r[i]);
		}
	}

	return rect;
}

real_t ConcavePolygonShape2D::get_enclosing_radius() const {
	Vector<Vector2> data = get_segments();
	const Vector2 *read = data.ptr();
	real_t r = 0.0;
	for (int i(0); i < data.size(); i++) {
		r = MAX(read[i].length_squared(), r);
	}
	return Math::sqrt(r);
}

void ConcavePolygonShape2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_segments", "segments"), &ConcavePolygonShape2D::set_segments);
	ClassRegistry::bind_method(D_METHOD("get_segments"), &ConcavePolygonShape2D::get_segments);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR2_ARRAY, "segments"), "set_segments", "get_segments");
}

ConcavePolygonShape2D::ConcavePolygonShape2D() :
		Shape2D(PhysicsSystem2D::get_singleton()->concave_polygon_shape_create()) {
	Vector<Vector2> empty;
	set_segments(empty);
}

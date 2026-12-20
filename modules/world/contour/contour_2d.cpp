/**************************************************************************/
/*  contour_2d.cpp                                                        */

#include "contour_2d.h"

#include "contour_edges.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/planar/physics/collision_polygon_planar.h"
#include "systems/rendering/rendering_system.h"

Contour2D::Contour2D() {
	set_texture_repeat(TEXTURE_REPEAT_ENABLED);
}

void Contour2D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_DRAW: {
			Vector<Color> white;
			white.push_back(Color(1, 1, 1));
			for (const ContourMesh::Surface &surface : get_surfaces()) {
				RS::get_singleton()->canvas_item_add_triangle_array(get_canvas_item(), surface.indices, surface.vertices, white, surface.uvs, Vector<int>(), Vector<float>(), surface.texture->get_scaled_rid());
			}
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			_queue_collision_update();
		} break;
	}
}

void Contour2D::_points_changed() {
	queue_redraw();
	_queue_collision_update();
}

// Many edits in one frame write the polygon once, because a collision polygon
// rebuilds its physics shapes on every write.
void Contour2D::_queue_collision_update() {
	if (collision_queued || collision_path.is_empty() || !is_inside_stage()) {
		return;
	}
	collision_queued = true;
	member_callable(this, &Contour2D::_update_collision).call_deferred();
}

// shortcut: the vertices go in unchanged, so the collision polygon must share
// the shape's transform, as a child at the origin does. Upgrade when a polygon
// elsewhere in the scene needs to follow a shape.
void Contour2D::_update_collision() {
	collision_queued = false;
	CollisionPolygon2D *polygon = has_entity(collision_path) ? Object::cast_to<CollisionPolygon2D>(get_entity(collision_path)) : nullptr;
	if (polygon == nullptr) {
		return;
	}
	if (points.is_null()) {
		polygon->set_polygon(Vector<Point2>());
		return;
	}
	const ContourMesh::Outline outline = ContourMesh::make_outline(**points);
	const int count = ContourEdges::get_vertex_count(outline.vertices, outline.closed);
	// A closed outline repeats its first vertex, which a polygon must not.
	const CollisionPolygon2D::BuildMode mode = outline.closed && count >= 3 ? CollisionPolygon2D::BUILD_SOLIDS : CollisionPolygon2D::BUILD_SEGMENTS;
	if (polygon->get_build_mode() != mode) {
		polygon->set_build_mode(mode);
	}
	polygon->set_polygon(outline.vertices.slice(0, count));
}

void Contour2D::set_points(const Ref<ContourPoints> &in_points_arg) {
	if (points == in_points_arg) {
		return;
	}
	if (points.is_valid()) {
		points->disconnect_changed(member_callable(this, &Contour2D::_points_changed));
	}
	points = in_points_arg;
	if (points.is_valid()) {
		points->connect_changed(member_callable(this, &Contour2D::_points_changed));
	}
	_points_changed();
}

Ref<ContourPoints> Contour2D::get_points() const {
	return points;
}

void Contour2D::set_style(const Ref<ContourStyle> &in_style) {
	if (style == in_style) {
		return;
	}
	if (style.is_valid()) {
		style->disconnect_changed(member_callable((CanvasItem *)this, &CanvasItem::queue_redraw));
	}
	style = in_style;
	if (style.is_valid()) {
		style->connect_changed(member_callable((CanvasItem *)this, &CanvasItem::queue_redraw));
	}
	queue_redraw();
}

Ref<ContourStyle> Contour2D::get_style() const {
	return style;
}

void Contour2D::set_collision_path(const EntityPath &in_path) {
	if (collision_path == in_path) {
		return;
	}
	collision_path = in_path;
	_queue_collision_update();
}

EntityPath Contour2D::get_collision_path() const {
	return collision_path;
}

Vector<ContourMesh::Surface> Contour2D::get_surfaces() const {
	if (points.is_null() || style.is_null()) {
		return Vector<ContourMesh::Surface>();
	}
	return ContourMesh::build(ContourMesh::make_outline(**points), **style);
}

void Contour2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_points", "points"), &Contour2D::set_points);
	ClassRegistry::bind_method(D_METHOD("get_points"), &Contour2D::get_points);
	ClassRegistry::bind_method(D_METHOD("set_style", "style"), &Contour2D::set_style);
	ClassRegistry::bind_method(D_METHOD("get_style"), &Contour2D::get_style);
	ClassRegistry::bind_method(D_METHOD("set_collision_path", "path"), &Contour2D::set_collision_path);
	ClassRegistry::bind_method(D_METHOD("get_collision_path"), &Contour2D::get_collision_path);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "points", PROPERTY_HINT_RESOURCE_TYPE, "ContourPoints"), "set_points", "get_points");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "style", PROPERTY_HINT_RESOURCE_TYPE, "ContourStyle"), "set_style", "get_style");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "collision_path", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "CollisionPolygon2D"), "set_collision_path", "get_collision_path");
}

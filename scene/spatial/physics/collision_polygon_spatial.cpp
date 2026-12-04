/**************************************************************************/
/*  collision_polygon_spatial.cpp                                              */

#include "collision_polygon_spatial.h"

#include "core/math/geometry_planar.h"
#include "core/object/class_registry.h"
#include "scene/resources/spatial/convex_polygon_shape_spatial.h"
#include "scene/spatial/physics/collision_object_spatial.h"
#include "scene/stage/stage.h"

void CollisionPolygon3D::_build_polygon() {
	if (!collision_object) {
		return;
	}

	collision_object->shape_owner_clear_shapes(owner_id);

	if (polygon.is_empty()) {
		return;
	}

	Vector<Vector<Vector2>> decomp = Geometry2D::decompose_polygon_in_convex(polygon);
	if (decomp.is_empty()) {
		return;
	}

	//here comes the sun, lalalala
	//decompose concave into multiple convex polygons and add them

	for (int i = 0; i < decomp.size(); i++) {
		Ref<ConvexPolygonShape3D> convex = heap_new(ConvexPolygonShape3D);
		Vector<Vector3> cp;
		int cs = decomp[i].size();
		cp.resize(cs * 2);
		{
			Vector3 *w = cp.ptrw();
			int idx = 0;
			for (int j = 0; j < cs; j++) {
				Vector2 d = decomp[i][j];
				w[idx++] = Vector3(d.x, d.y, depth * 0.5);
				w[idx++] = Vector3(d.x, d.y, -depth * 0.5);
			}
		}

		convex->set_points(cp);
		convex->set_margin(margin);
		convex->set_debug_color(debug_color);
		convex->set_debug_fill(debug_fill);
		collision_object->shape_owner_add_shape(owner_id, convex);
		collision_object->shape_owner_set_disabled(owner_id, disabled);
	}
}

void CollisionPolygon3D::_update_in_shape_owner(bool in_xform_only) {
	collision_object->shape_owner_set_transform(owner_id, get_transform());
	if (in_xform_only) {
		return;
	}
	collision_object->shape_owner_set_disabled(owner_id, disabled);
}

void CollisionPolygon3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_PARENTED: {
			collision_object = Object::cast_to<CollisionObject3D>(get_parent());
			if (collision_object) {
				owner_id = collision_object->create_shape_owner(this);
				_build_polygon();
				_update_in_shape_owner();
			}
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			if (collision_object) {
				_update_in_shape_owner();
			}
		} break;

		case NOTIFICATION_LOCAL_TRANSFORM_CHANGED: {
			if (collision_object) {
				_update_in_shape_owner(true);
			}
			update_configuration_warnings();
		} break;

		case NOTIFICATION_UNPARENTED: {
			if (collision_object) {
				collision_object->remove_shape_owner(owner_id);
			}
			owner_id = 0;
			collision_object = nullptr;
		} break;
	}
}

void CollisionPolygon3D::set_polygon(const Vector<Point2> &in_polygon) {
	polygon = in_polygon;
	if (collision_object) {
		_build_polygon();
	}
	update_configuration_warnings();
	update_gizmos();
}

Vector<Point2> CollisionPolygon3D::get_polygon() const {
	return polygon;
}

AABB CollisionPolygon3D::get_item_rect() const {
	return aabb;
}

void CollisionPolygon3D::set_depth(real_t in_depth) {
	depth = in_depth;
	_build_polygon();
	update_gizmos();
}

real_t CollisionPolygon3D::get_depth() const {
	return depth;
}

void CollisionPolygon3D::set_disabled(bool in_disabled) {
	disabled = in_disabled;
	update_gizmos();

	if (collision_object) {
		collision_object->shape_owner_set_disabled(owner_id, in_disabled);
	}
}

bool CollisionPolygon3D::is_disabled() const {
	return disabled;
}

Color CollisionPolygon3D::_get_default_debug_color() const {
	const Stage *st = Stage::get_singleton();
	return st ? st->get_debug_collisions_color() : Color(0.0, 0.0, 0.0, 0.0);
}

void CollisionPolygon3D::set_debug_color(const Color &in_color) {
	if (debug_color == in_color) {
		return;
	}

	debug_color = in_color;

	update_gizmos();
}

Color CollisionPolygon3D::get_debug_color() const {
	return debug_color;
}

void CollisionPolygon3D::set_debug_fill_enabled(bool in_enable) {
	if (debug_fill == in_enable) {
		return;
	}

	debug_fill = in_enable;

	update_gizmos();
}

bool CollisionPolygon3D::get_debug_fill_enabled() const {
	return debug_fill;
}

#ifdef DEBUG_ENABLED

bool CollisionPolygon3D::_property_can_revert(const StringName &in_name_arg) const {
	if (in_name_arg == "debug_color") {
		return true;
	}
	return false;
}

bool CollisionPolygon3D::_property_get_revert(const StringName &in_name_arg, Variant &out_property) const {
	if (in_name_arg == "debug_color") {
		out_property = _get_default_debug_color();
		return true;
	}
	return false;
}

void CollisionPolygon3D::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name == "debug_color") {
		if (debug_color == _get_default_debug_color()) {
			in_property.usage = PROPERTY_USAGE_DEFAULT & ~PROPERTY_USAGE_STORAGE;
		} else {
			in_property.usage = PROPERTY_USAGE_DEFAULT;
		}
	}
}

#endif // DEBUG_ENABLED

real_t CollisionPolygon3D::get_margin() const {
	return margin;
}

void CollisionPolygon3D::set_margin(real_t in_margin) {
	margin = in_margin;
	if (collision_object) {
		_build_polygon();
	}
}

PackedStringArray CollisionPolygon3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity3D::get_configuration_warnings();

	if (!Object::cast_to<CollisionObject3D>(get_parent())) {
		warnings.push_back(RTR("CollisionPolygon3D only serves to provide a collision shape to a CollisionObject3D derived node.\nPlease only use it as a child of Area3D, StaticBody3D, RigidBody3D, CharacterBody3D, etc. to give them a shape."));
	}

	if (polygon.is_empty()) {
		warnings.push_back(RTR("An empty CollisionPolygon3D has no effect on collision."));
	}

	Vector3 scale = get_transform().get_basis().get_scale();
	if (!(Math::is_zero_approx(scale.x - scale.y) && Math::is_zero_approx(scale.y - scale.z))) {
		warnings.push_back(RTR("A non-uniformly scaled CollisionPolygon3D node will probably not function as expected.\nPlease make its scale uniform (i.e. the same on all axes), and change its polygon's vertices instead."));
	}

	return warnings;
}

bool CollisionPolygon3D::_is_editable_3d_polygon() const {
	return true;
}

void CollisionPolygon3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_depth", "depth"), &CollisionPolygon3D::set_depth);
	ClassRegistry::bind_method(D_METHOD("get_depth"), &CollisionPolygon3D::get_depth);

	ClassRegistry::bind_method(D_METHOD("set_polygon", "polygon"), &CollisionPolygon3D::set_polygon);
	ClassRegistry::bind_method(D_METHOD("get_polygon"), &CollisionPolygon3D::get_polygon);

	ClassRegistry::bind_method(D_METHOD("set_disabled", "disabled"), &CollisionPolygon3D::set_disabled);
	ClassRegistry::bind_method(D_METHOD("is_disabled"), &CollisionPolygon3D::is_disabled);

	ClassRegistry::bind_method(D_METHOD("set_debug_color", "color"), &CollisionPolygon3D::set_debug_color);
	ClassRegistry::bind_method(D_METHOD("get_debug_color"), &CollisionPolygon3D::get_debug_color);

	ClassRegistry::bind_method(D_METHOD("set_enable_debug_fill", "enable"), &CollisionPolygon3D::set_debug_fill_enabled);
	ClassRegistry::bind_method(D_METHOD("get_enable_debug_fill"), &CollisionPolygon3D::get_debug_fill_enabled);

	ClassRegistry::bind_method(D_METHOD("set_margin", "margin"), &CollisionPolygon3D::set_margin);
	ClassRegistry::bind_method(D_METHOD("get_margin"), &CollisionPolygon3D::get_margin);

	ClassRegistry::bind_method(D_METHOD("_is_editable_3d_polygon"), &CollisionPolygon3D::_is_editable_3d_polygon);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "depth", PROPERTY_HINT_NONE, "suffix:m"), "set_depth", "get_depth");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "disabled"), "set_disabled", "is_disabled");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR2_ARRAY, "polygon"), "set_polygon", "get_polygon");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "margin", PROPERTY_HINT_RANGE, "0.001,10,0.001,suffix:m"), "set_margin", "get_margin");

	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "debug_color"), "set_debug_color", "get_debug_color");
	// Default value depends on a project setting, override for doc generation purposes.
	ADD_PROPERTY_DEFAULT("debug_color", Color(0.0, 0.0, 0.0, 0.0));

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "debug_fill"), "set_enable_debug_fill", "get_enable_debug_fill");
}

CollisionPolygon3D::CollisionPolygon3D() {
	set_notify_local_transform(true);
	debug_color = _get_default_debug_color();
}

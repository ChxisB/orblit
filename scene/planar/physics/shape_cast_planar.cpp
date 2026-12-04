/**************************************************************************/
/*  shape_cast_planar.cpp                                                     */

#include "shape_cast_planar.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/planar/physics/collision_object_planar.h"
#include "scene/resources/world_planar.h"
#include "scene/stage/stage.h"
#include "systems/physics_planar/direct_states/physics_direct_space_state_planar.h"
#include "systems/physics_planar/physics_system_planar.h"

void ShapeCast2D::set_target_position(const Vector2 &in_point) {
	target_position = in_point;
	if (is_inside_stage() && (Engine::get_singleton()->is_editor_hint() || PhysicsSystem2D::get_singleton()->debug_is_enabled())) {
		queue_redraw();
	}
}

Vector2 ShapeCast2D::get_target_position() const {
	return target_position;
}

void ShapeCast2D::set_margin(real_t in_margin) {
	margin = in_margin;
}

real_t ShapeCast2D::get_margin() const {
	return margin;
}

void ShapeCast2D::set_max_results(int in_max_results) {
	max_results = in_max_results;
}

int ShapeCast2D::get_max_results() const {
	return max_results;
}

void ShapeCast2D::set_collision_mask(uint32_t in_mask_arg) {
	collision_mask = in_mask_arg;
}

uint32_t ShapeCast2D::get_collision_mask() const {
	return collision_mask;
}

void ShapeCast2D::set_collision_mask_value(int in_layer_number, bool in_value) {
	RETURN_IF_MSG(in_layer_number < 1, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_IF_MSG(in_layer_number > 32, "Collision layer number must be between 1 and 32 inclusive.");
	uint32_t mask = get_collision_mask();
	if (in_value) {
		mask |= 1 << (in_layer_number - 1);
	} else {
		mask &= ~(1 << (in_layer_number - 1));
	}
	set_collision_mask(mask);
}

bool ShapeCast2D::get_collision_mask_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 32, false, "Collision layer number must be between 1 and 32 inclusive.");
	return get_collision_mask() & (1 << (in_layer_number - 1));
}

int ShapeCast2D::get_collision_count() const {
	return result.size();
}

bool ShapeCast2D::is_colliding() const {
	return collided;
}

Object *ShapeCast2D::get_collider(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_idx_arg, result.size(), nullptr, "No collider found.");

	if (result[in_idx_arg].collider_id.is_null()) {
		return nullptr;
	}
	return ObjectRegistry::get_instance(result[in_idx_arg].collider_id);
}

RID ShapeCast2D::get_collider_rid(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_idx_arg, result.size(), RID(), "No collider RID found.");
	return result[in_idx_arg].rid;
}

int ShapeCast2D::get_collider_shape(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_idx_arg, result.size(), -1, "No collider shape found.");
	return result[in_idx_arg].shape;
}

Vector2 ShapeCast2D::get_collision_point(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_idx_arg, result.size(), Vector2(), "No collision point found.");
	return result[in_idx_arg].point;
}

Vector2 ShapeCast2D::get_collision_normal(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_idx_arg, result.size(), Vector2(), "No collision normal found.");
	return result[in_idx_arg].normal;
}

real_t ShapeCast2D::get_closest_collision_safe_fraction() const {
	return collision_safe_fraction;
}

real_t ShapeCast2D::get_closest_collision_unsafe_fraction() const {
	return collision_unsafe_fraction;
}

void ShapeCast2D::set_enabled(bool in_enabled) {
	enabled = in_enabled;
	queue_redraw();
	if (is_inside_stage() && !Engine::get_singleton()->is_editor_hint()) {
		set_internal_step_enabled(in_enabled);
	}
	if (!in_enabled) {
		collided = false;
	}
}

bool ShapeCast2D::is_enabled() const {
	return enabled;
}

void ShapeCast2D::set_shape(const Ref<Shape2D> &in_shape) {
	if (in_shape == shape) {
		return;
	}
	if (shape.is_valid()) {
		shape->disconnect_changed(member_callable(this, &ShapeCast2D::_shape_changed));
	}
	shape = in_shape;
	if (shape.is_valid()) {
		shape->connect_changed(member_callable(this, &ShapeCast2D::_shape_changed));
		shape_rid = shape->get_rid();
	}

	update_configuration_warnings();
	queue_redraw();
}

Ref<Shape2D> ShapeCast2D::get_shape() const {
	return shape;
}

void ShapeCast2D::set_exclude_parent_body(bool in_exclude_parent_body) {
	if (exclude_parent_body == in_exclude_parent_body) {
		return;
	}
	exclude_parent_body = in_exclude_parent_body;

	if (!is_inside_stage()) {
		return;
	}
	if (Object::cast_to<CollisionObject2D>(get_parent())) {
		if (exclude_parent_body) {
			exclude.insert(Object::cast_to<CollisionObject2D>(get_parent())->get_rid());
		} else {
			exclude.erase(Object::cast_to<CollisionObject2D>(get_parent())->get_rid());
		}
	}
}

bool ShapeCast2D::get_exclude_parent_body() const {
	return exclude_parent_body;
}

void ShapeCast2D::_shape_changed() {
	queue_redraw();
}

void ShapeCast2D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (enabled && !Engine::get_singleton()->is_editor_hint()) {
				set_internal_step_enabled(true);
			} else {
				set_internal_step_enabled(false);
			}
			if (Object::cast_to<CollisionObject2D>(get_parent())) {
				if (exclude_parent_body) {
					exclude.insert(Object::cast_to<CollisionObject2D>(get_parent())->get_rid());
				} else {
					exclude.erase(Object::cast_to<CollisionObject2D>(get_parent())->get_rid());
				}
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			if (enabled) {
				set_internal_step_enabled(false);
			}
		} break;

		case NOTIFICATION_DRAW: {
#ifdef TOOLS_ENABLED
			RETURN_IF(!is_inside_stage());
			if (!Engine::get_singleton()->is_editor_hint() && !PhysicsSystem2D::get_singleton()->debug_is_enabled()) {
				break;
			}
			if (shape.is_null()) {
				break;
			}
			Color draw_col = collided ? Color(1.0, 0.01, 0) : get_stage()->get_debug_collisions_color();
			if (!enabled) {
				float g = draw_col.get_v();
				draw_col.r = g;
				draw_col.g = g;
				draw_col.b = g;
			}
			// Draw continuous chain of shapes along the cast.
			const int steps = MAX(2, target_position.length() / shape->get_rect().get_size().length() * 4);
			for (int i = 0; i <= steps; ++i) {
				Vector2 t = (real_t(i) / steps) * target_position;
				draw_set_transform(t, 0.0, Size2(1, 1));
				shape->draw(get_canvas_item(), draw_col);
			}
			draw_set_transform(Vector2(), 0.0, Size2(1, 1));

			// Draw an arrow indicating where the ShapeCast is pointing to.
			if (target_position != Vector2()) {
				const real_t max_arrow_size = 6;
				const real_t line_width = 1.4;
				bool no_line = target_position.length() < line_width;
				real_t arrow_size = CLAMP(target_position.length() * 2 / 3, line_width, max_arrow_size);

				if (no_line) {
					arrow_size = target_position.length();
				} else {
					draw_line(Vector2(), target_position - target_position.normalized() * arrow_size, draw_col, line_width);
				}

				Transform2D xf;
				xf.rotate(target_position.angle());
				xf.translate_local(Vector2(no_line ? 0 : target_position.length() - arrow_size, 0));

				Vector<Vector2> pts = {
					xf.xform(Vector2(arrow_size, 0)),
					xf.xform(Vector2(0, 0.5 * arrow_size)),
					xf.xform(Vector2(0, -0.5 * arrow_size))
				};

				Vector<Color> cols = { draw_col, draw_col, draw_col };

				draw_primitive(pts, cols, Vector<Vector2>());
			}
#endif
		} break;

		case NOTIFICATION_INTERNAL_STEP: {
			if (!enabled) {
				break;
			}
			_update_shapecast_state();
		} break;
	}
}

void ShapeCast2D::_update_shapecast_state() {
	result.clear();

	RETURN_IF_MSG(shape.is_null(), "Invalid shape.");

	Ref<World2D> w2d = get_world_2d();
	RETURN_IF(w2d.is_null());

	PhysicsDirectSpaceState2D *dss = PhysicsSystem2D::get_singleton()->space_get_direct_state(w2d->get_space());
	RETURN_IF_NULL(dss);

	Transform2D gt = get_global_transform();

	PS2DT::ShapeParameters params;
	params.shape_rid = shape_rid;
	params.transform = gt;
	params.motion = gt.basis_xform(target_position);
	params.margin = margin;
	params.exclude = exclude;
	params.collision_mask = collision_mask;
	params.collide_with_bodies = collide_with_bodies;
	params.collide_with_areas = collide_with_areas;

	collision_safe_fraction = 0.0;
	collision_unsafe_fraction = 0.0;

	bool prev_collision_state = collided;

	if (target_position != Vector2()) {
		dss->cast_motion(params, collision_safe_fraction, collision_unsafe_fraction);
		if (collision_unsafe_fraction < 1.0) {
			// Move shape transform to the point of impact,
			// so we can collect contact info at that point.
			gt.set_origin(gt.get_origin() + params.motion * (collision_unsafe_fraction + CMP_EPSILON));
			params.transform = gt;
		}
	}
	// Regardless of whether the shape is stuck or it's moved along
	// the motion vector, we'll only consider static collisions from now on.
	params.motion = Vector2();

	bool intersected = true;
	while (intersected && result.size() < max_results) {
		PS2DT::ShapeRestInfo info;
		intersected = dss->rest_info(params, &info);
		if (intersected) {
			result.push_back(info);
			params.exclude.insert(info.rid);
		}
	}
	collided = !result.is_empty();

	if (prev_collision_state != collided) {
		queue_redraw();
	}
}

void ShapeCast2D::force_shapecast_update() {
	_update_shapecast_state();
}

void ShapeCast2D::add_exception_rid(const RID &in_rid) {
	exclude.insert(in_rid);
}

void ShapeCast2D::add_exception(RequiredParam<const CollisionObject2D> in_node_arg) {
	EXTRACT_PARAM_OR_FAIL_MSG(node, in_node_arg, "The passed Entity must be an instance of CollisionObject2D.");
	add_exception_rid(node->get_rid());
}

void ShapeCast2D::remove_exception_rid(const RID &in_rid) {
	exclude.erase(in_rid);
}

void ShapeCast2D::remove_exception(RequiredParam<const CollisionObject2D> in_node_arg) {
	EXTRACT_PARAM_OR_FAIL_MSG(node, in_node_arg, "The passed Entity must be an instance of CollisionObject2D.");
	remove_exception_rid(node->get_rid());
}

void ShapeCast2D::clear_exceptions() {
	exclude.clear();
}

void ShapeCast2D::set_collide_with_areas(bool in_clip) {
	collide_with_areas = in_clip;
}

bool ShapeCast2D::is_collide_with_areas_enabled() const {
	return collide_with_areas;
}

void ShapeCast2D::set_collide_with_bodies(bool in_clip) {
	collide_with_bodies = in_clip;
}

bool ShapeCast2D::is_collide_with_bodies_enabled() const {
	return collide_with_bodies;
}

Array ShapeCast2D::get_collision_result() const {
	Array ret;

	for (int i = 0; i < result.size(); ++i) {
		const PS2DT::ShapeRestInfo &sri = result[i];

		Dictionary col;
		col["point"] = sri.point;
		col["normal"] = sri.normal;
		col["rid"] = sri.rid;
		col["collider"] = ObjectRegistry::get_instance(sri.collider_id);
		col["collider_id"] = sri.collider_id;
		col["shape"] = sri.shape;
		col["linear_velocity"] = sri.linear_velocity;

		ret.push_back(col);
	}
	return ret;
}

PackedStringArray ShapeCast2D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity2D::get_configuration_warnings();

	if (shape.is_null()) {
		warnings.push_back(RTR("This node cannot interact with other objects unless a Shape2D is assigned."));
	}
	return warnings;
}

void ShapeCast2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_enabled", "enabled"), &ShapeCast2D::set_enabled);
	ClassRegistry::bind_method(D_METHOD("is_enabled"), &ShapeCast2D::is_enabled);

	ClassRegistry::bind_method(D_METHOD("set_shape", "shape"), &ShapeCast2D::set_shape);
	ClassRegistry::bind_method(D_METHOD("get_shape"), &ShapeCast2D::get_shape);

	ClassRegistry::bind_method(D_METHOD("set_target_position", "local_point"), &ShapeCast2D::set_target_position);
	ClassRegistry::bind_method(D_METHOD("get_target_position"), &ShapeCast2D::get_target_position);

	ClassRegistry::bind_method(D_METHOD("set_margin", "margin"), &ShapeCast2D::set_margin);
	ClassRegistry::bind_method(D_METHOD("get_margin"), &ShapeCast2D::get_margin);

	ClassRegistry::bind_method(D_METHOD("set_max_results", "max_results"), &ShapeCast2D::set_max_results);
	ClassRegistry::bind_method(D_METHOD("get_max_results"), &ShapeCast2D::get_max_results);

	ClassRegistry::bind_method(D_METHOD("is_colliding"), &ShapeCast2D::is_colliding);
	ClassRegistry::bind_method(D_METHOD("get_collision_count"), &ShapeCast2D::get_collision_count);

	ClassRegistry::bind_method(D_METHOD("force_shapecast_update"), &ShapeCast2D::force_shapecast_update);

	ClassRegistry::bind_method(D_METHOD("get_collider", "index"), &ShapeCast2D::get_collider);
	ClassRegistry::bind_method(D_METHOD("get_collider_rid", "index"), &ShapeCast2D::get_collider_rid);
	ClassRegistry::bind_method(D_METHOD("get_collider_shape", "index"), &ShapeCast2D::get_collider_shape);
	ClassRegistry::bind_method(D_METHOD("get_collision_point", "index"), &ShapeCast2D::get_collision_point);
	ClassRegistry::bind_method(D_METHOD("get_collision_normal", "index"), &ShapeCast2D::get_collision_normal);

	ClassRegistry::bind_method(D_METHOD("get_closest_collision_safe_fraction"), &ShapeCast2D::get_closest_collision_safe_fraction);
	ClassRegistry::bind_method(D_METHOD("get_closest_collision_unsafe_fraction"), &ShapeCast2D::get_closest_collision_unsafe_fraction);

	ClassRegistry::bind_method(D_METHOD("add_exception_rid", "rid"), &ShapeCast2D::add_exception_rid);
	ClassRegistry::bind_method(D_METHOD("add_exception", "node"), &ShapeCast2D::add_exception);

	ClassRegistry::bind_method(D_METHOD("remove_exception_rid", "rid"), &ShapeCast2D::remove_exception_rid);
	ClassRegistry::bind_method(D_METHOD("remove_exception", "node"), &ShapeCast2D::remove_exception);

	ClassRegistry::bind_method(D_METHOD("clear_exceptions"), &ShapeCast2D::clear_exceptions);

	ClassRegistry::bind_method(D_METHOD("set_collision_mask", "mask"), &ShapeCast2D::set_collision_mask);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask"), &ShapeCast2D::get_collision_mask);

	ClassRegistry::bind_method(D_METHOD("set_collision_mask_value", "layer_number", "value"), &ShapeCast2D::set_collision_mask_value);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask_value", "layer_number"), &ShapeCast2D::get_collision_mask_value);

	ClassRegistry::bind_method(D_METHOD("set_exclude_parent_body", "mask"), &ShapeCast2D::set_exclude_parent_body);
	ClassRegistry::bind_method(D_METHOD("get_exclude_parent_body"), &ShapeCast2D::get_exclude_parent_body);

	ClassRegistry::bind_method(D_METHOD("set_collide_with_areas", "enable"), &ShapeCast2D::set_collide_with_areas);
	ClassRegistry::bind_method(D_METHOD("is_collide_with_areas_enabled"), &ShapeCast2D::is_collide_with_areas_enabled);

	ClassRegistry::bind_method(D_METHOD("set_collide_with_bodies", "enable"), &ShapeCast2D::set_collide_with_bodies);
	ClassRegistry::bind_method(D_METHOD("is_collide_with_bodies_enabled"), &ShapeCast2D::is_collide_with_bodies_enabled);

	ClassRegistry::bind_method(D_METHOD("get_collision_result"), &ShapeCast2D::get_collision_result);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "shape", PROPERTY_HINT_RESOURCE_TYPE, Shape2D::get_static_class_name()), "set_shape", "get_shape");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "exclude_parent"), "set_exclude_parent_body", "get_exclude_parent_body");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "target_position", PROPERTY_HINT_NONE, "suffix:px"), "set_target_position", "get_target_position");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "margin", PROPERTY_HINT_RANGE, "0,100,0.01,suffix:px"), "set_margin", "get_margin");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_results"), "set_max_results", "get_max_results");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_mask", PROPERTY_HINT_LAYERS_2D_PHYSICS), "set_collision_mask", "get_collision_mask");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "collision_result", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "", "get_collision_result");
	ADD_GROUP("Collide With", "collide_with");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "collide_with_areas"), "set_collide_with_areas", "is_collide_with_areas_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "collide_with_bodies"), "set_collide_with_bodies", "is_collide_with_bodies_enabled");
}

ShapeCast2D::ShapeCast2D() {
	set_hide_clip_children(true);

#ifdef DEBUG_ENABLED
	PhysicsSystem2D::get_singleton()->connect("_debug_changed", member_callable((CanvasItem *)this, &CanvasItem::queue_redraw));
#endif
}

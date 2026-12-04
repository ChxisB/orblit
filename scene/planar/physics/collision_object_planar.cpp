/**************************************************************************/
/*  collision_object_planar.cpp                                               */

#include "collision_object_planar.h"

#include "core/object/class_registry.h"
#include "scene/resources/world_planar.h"
#include "systems/physics_planar/physics_system_planar.h"

void CollisionObject2D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			Transform2D gl_transform = get_global_transform();

			if (area) {
				PhysicsSystem2D::get_singleton()->area_set_transform(rid, gl_transform);
			} else {
				PhysicsSystem2D::get_singleton()->body_set_state(rid, PS2DE::BODY_STATE_TRANSFORM, gl_transform);
			}

			bool disabled = !is_enabled();

			if (disabled && (disable_mode != DISABLE_MODE_REMOVE)) {
				_apply_disabled();
			}

			if (!disabled || (disable_mode != DISABLE_MODE_REMOVE)) {
				Ref<World2D> world_ref = get_world_2d();
				RETURN_IF(world_ref.is_null());
				RID space = world_ref->get_space();
				if (area) {
					PhysicsSystem2D::get_singleton()->area_set_space(rid, space);
				} else {
					PhysicsSystem2D::get_singleton()->body_set_space(rid, space);
				}
				_space_changed(space);
			}

			_update_pickable();
		} break;

		case NOTIFICATION_ENTER_CANVAS: {
			if (area) {
				PhysicsSystem2D::get_singleton()->area_attach_canvas_instance_id(rid, get_canvas_layer_instance_id());
			} else {
				PhysicsSystem2D::get_singleton()->body_attach_canvas_instance_id(rid, get_canvas_layer_instance_id());
			}
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			_update_pickable();
		} break;

		case NOTIFICATION_TRANSFORM_CHANGED: {
			if (only_update_transform_changes) {
				return;
			}

			Transform2D gl_transform = get_global_transform();

			if (area) {
				PhysicsSystem2D::get_singleton()->area_set_transform(rid, gl_transform);
			} else {
				PhysicsSystem2D::get_singleton()->body_set_state(rid, PS2DE::BODY_STATE_TRANSFORM, gl_transform);
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			bool disabled = !is_enabled();

			if (!disabled || (disable_mode != DISABLE_MODE_REMOVE)) {
				if (callback_lock > 0) {
					PRINT_ERROR("Removing a CollisionObject node during a physics callback is not allowed and will cause undesired behavior. Remove with call_deferred() instead.");
				} else {
					if (area) {
						PhysicsSystem2D::get_singleton()->area_set_space(rid, RID());
					} else {
						PhysicsSystem2D::get_singleton()->body_set_space(rid, RID());
					}
					_space_changed(RID());
				}
			}

			if (disabled && (disable_mode != DISABLE_MODE_REMOVE)) {
				_apply_enabled();
			}
		} break;

		case NOTIFICATION_EXIT_CANVAS: {
			if (area) {
				PhysicsSystem2D::get_singleton()->area_attach_canvas_instance_id(rid, ObjectID());
			} else {
				PhysicsSystem2D::get_singleton()->body_attach_canvas_instance_id(rid, ObjectID());
			}
		} break;

		case NOTIFICATION_WORLD_2D_CHANGED: {
			RID space = get_world_2d()->get_space();
			if (area) {
				PhysicsSystem2D::get_singleton()->area_set_space(rid, space);
			} else {
				PhysicsSystem2D::get_singleton()->body_set_space(rid, space);
			}
			_space_changed(space);
		} break;

		case NOTIFICATION_DISABLED: {
			_apply_disabled();
		} break;

		case NOTIFICATION_ENABLED: {
			_apply_enabled();
		} break;
	}
}

void CollisionObject2D::set_collision_layer(uint32_t in_layer) {
	collision_layer = in_layer;
	if (area) {
		PhysicsSystem2D::get_singleton()->area_set_collision_layer(get_rid(), in_layer);
	} else {
		PhysicsSystem2D::get_singleton()->body_set_collision_layer(get_rid(), in_layer);
	}
}

uint32_t CollisionObject2D::get_collision_layer() const {
	return collision_layer;
}

void CollisionObject2D::set_collision_mask(uint32_t in_mask_arg) {
	collision_mask = in_mask_arg;
	if (area) {
		PhysicsSystem2D::get_singleton()->area_set_collision_mask(get_rid(), in_mask_arg);
	} else {
		PhysicsSystem2D::get_singleton()->body_set_collision_mask(get_rid(), in_mask_arg);
	}
}

uint32_t CollisionObject2D::get_collision_mask() const {
	return collision_mask;
}

void CollisionObject2D::set_collision_layer_value(int in_layer_number, bool in_value) {
	RETURN_IF_MSG(in_layer_number < 1, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_IF_MSG(in_layer_number > 32, "Collision layer number must be between 1 and 32 inclusive.");
	uint32_t collision_layer_new = get_collision_layer();
	if (in_value) {
		collision_layer_new |= 1 << (in_layer_number - 1);
	} else {
		collision_layer_new &= ~(1 << (in_layer_number - 1));
	}
	set_collision_layer(collision_layer_new);
}

bool CollisionObject2D::get_collision_layer_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 32, false, "Collision layer number must be between 1 and 32 inclusive.");
	return get_collision_layer() & (1 << (in_layer_number - 1));
}

void CollisionObject2D::set_collision_mask_value(int in_layer_number, bool in_value) {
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

bool CollisionObject2D::get_collision_mask_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 32, false, "Collision layer number must be between 1 and 32 inclusive.");
	return get_collision_mask() & (1 << (in_layer_number - 1));
}

void CollisionObject2D::set_collision_priority(real_t in_priority) {
	collision_priority = in_priority;
	if (!area) {
		PhysicsSystem2D::get_singleton()->body_set_collision_priority(get_rid(), in_priority);
	}
}

real_t CollisionObject2D::get_collision_priority() const {
	return collision_priority;
}

void CollisionObject2D::set_disable_mode(DisableMode in_mode) {
	if (disable_mode == in_mode) {
		return;
	}

	bool disabled = is_inside_stage() && !is_enabled();

	if (disabled) {
		// Cancel previous disable mode.
		_apply_enabled();
	}

	disable_mode = in_mode;

	if (disabled) {
		// Apply new disable mode.
		_apply_disabled();
	}
}

CollisionObject2D::DisableMode CollisionObject2D::get_disable_mode() const {
	return disable_mode;
}

void CollisionObject2D::_apply_disabled() {
	switch (disable_mode) {
		case DISABLE_MODE_REMOVE: {
			if (is_inside_stage()) {
				if (callback_lock > 0) {
					PRINT_ERROR("Disabling a CollisionObject node during a physics callback is not allowed and will cause undesired behavior. Disable with call_deferred() instead.");
				} else {
					if (area) {
						PhysicsSystem2D::get_singleton()->area_set_space(rid, RID());
					} else {
						PhysicsSystem2D::get_singleton()->body_set_space(rid, RID());
					}
					_space_changed(RID());
				}
			}
		} break;

		case DISABLE_MODE_MAKE_STATIC: {
			if (!area && (body_mode != PS2DE::BODY_MODE_STATIC)) {
				PhysicsSystem2D::get_singleton()->body_set_mode(rid, PS2DE::BODY_MODE_STATIC);
			}
		} break;

		case DISABLE_MODE_KEEP_ACTIVE: {
			// Nothing to do.
		} break;
	}
}

void CollisionObject2D::_apply_enabled() {
	switch (disable_mode) {
		case DISABLE_MODE_REMOVE: {
			if (is_inside_stage()) {
				RID space = get_world_2d()->get_space();
				if (area) {
					PhysicsSystem2D::get_singleton()->area_set_space(rid, space);
				} else {
					PhysicsSystem2D::get_singleton()->body_set_space(rid, space);
				}
				_space_changed(space);
			}
		} break;

		case DISABLE_MODE_MAKE_STATIC: {
			if (!area && (body_mode != PS2DE::BODY_MODE_STATIC)) {
				PhysicsSystem2D::get_singleton()->body_set_mode(rid, body_mode);
			}
		} break;

		case DISABLE_MODE_KEEP_ACTIVE: {
			// Nothing to do.
		} break;
	}
}

uint32_t CollisionObject2D::create_shape_owner(Object *in_owner) {
	ShapeData sd;
	uint32_t id;

	if (shapes.is_empty()) {
		id = 0;
	} else {
		id = shapes.back()->key() + 1;
	}

	sd.owner_id = in_owner ? in_owner->get_instance_id() : ObjectID();

	shapes[id] = sd;

	return id;
}

void CollisionObject2D::remove_shape_owner(uint32_t owner) {
	RETURN_IF(!shapes.has(owner));

	shape_owner_clear_shapes(owner);

	shapes.erase(owner);
}

void CollisionObject2D::shape_owner_set_disabled(uint32_t in_owner, bool in_disabled) {
	RETURN_IF(!shapes.has(in_owner));

	ShapeData &sd = shapes[in_owner];
	sd.disabled = in_disabled;
	for (int i = 0; i < sd.shapes.size(); i++) {
		if (area) {
			PhysicsSystem2D::get_singleton()->area_set_shape_disabled(rid, sd.shapes[i].index, in_disabled);
		} else {
			PhysicsSystem2D::get_singleton()->body_set_shape_disabled(rid, sd.shapes[i].index, in_disabled);
		}
	}
}

bool CollisionObject2D::is_shape_owner_disabled(uint32_t in_owner) const {
	RETURN_VALUE_IF(!shapes.has(in_owner), false);

	return shapes[in_owner].disabled;
}

void CollisionObject2D::shape_owner_set_one_way_collision(uint32_t in_owner, bool in_enable) {
	if (area) {
		return; //not for areas
	}

	RETURN_IF(!shapes.has(in_owner));

	ShapeData &sd = shapes[in_owner];
	sd.one_way_collision = in_enable;
	for (int i = 0; i < sd.shapes.size(); i++) {
		PhysicsSystem2D::get_singleton()->body_set_shape_as_one_way_collision(rid, sd.shapes[i].index, sd.one_way_collision, sd.one_way_collision_margin, sd.one_way_collision_direction);
	}
}

bool CollisionObject2D::is_shape_owner_one_way_collision_enabled(uint32_t in_owner) const {
	RETURN_VALUE_IF(!shapes.has(in_owner), false);

	return shapes[in_owner].one_way_collision;
}

void CollisionObject2D::shape_owner_set_one_way_collision_margin(uint32_t in_owner, real_t in_margin) {
	if (area) {
		return; //not for areas
	}

	RETURN_IF(!shapes.has(in_owner));

	ShapeData &sd = shapes[in_owner];
	sd.one_way_collision_margin = in_margin;
	for (int i = 0; i < sd.shapes.size(); i++) {
		PhysicsSystem2D::get_singleton()->body_set_shape_as_one_way_collision(rid, sd.shapes[i].index, sd.one_way_collision, sd.one_way_collision_margin, sd.one_way_collision_direction);
	}
}

void CollisionObject2D::shape_owner_set_one_way_collision_direction(uint32_t in_owner, const Vector2 &in_direction) {
	if (area) {
		return; //not for areas
	}

	RETURN_IF(!shapes.has(in_owner));

	ShapeData &sd = shapes[in_owner];
	sd.one_way_collision_direction = in_direction.normalized();
	for (int i = 0; i < sd.shapes.size(); i++) {
		PhysicsSystem2D::get_singleton()->body_set_shape_as_one_way_collision(rid, sd.shapes[i].index, sd.one_way_collision, sd.one_way_collision_margin, sd.one_way_collision_direction);
	}
}

real_t CollisionObject2D::get_shape_owner_one_way_collision_margin(uint32_t in_owner) const {
	RETURN_VALUE_IF(!shapes.has(in_owner), 0);

	return shapes[in_owner].one_way_collision_margin;
}

Vector2 CollisionObject2D::get_shape_owner_one_way_collision_direction(uint32_t in_owner) const {
	RETURN_VALUE_IF(!shapes.has(in_owner), Vector2());

	return shapes[in_owner].one_way_collision_direction;
}

void CollisionObject2D::get_shape_owners(List<uint32_t> *out_owners_arg) {
	for (const KeyValue<uint32_t, ShapeData> &E : shapes) {
		out_owners_arg->push_back(E.key);
	}
}

PackedInt32Array CollisionObject2D::_get_shape_owners() {
	PackedInt32Array ret;
	for (const KeyValue<uint32_t, ShapeData> &E : shapes) {
		ret.push_back(E.key);
	}

	return ret;
}

void CollisionObject2D::shape_owner_set_transform(uint32_t in_owner, const Transform2D &in_transform) {
	RETURN_IF(!shapes.has(in_owner));

	ShapeData &sd = shapes[in_owner];

	sd.xform = in_transform;
	for (int i = 0; i < sd.shapes.size(); i++) {
		if (area) {
			PhysicsSystem2D::get_singleton()->area_set_shape_transform(rid, sd.shapes[i].index, sd.xform);
		} else {
			PhysicsSystem2D::get_singleton()->body_set_shape_transform(rid, sd.shapes[i].index, sd.xform);
		}
	}
}

Transform2D CollisionObject2D::shape_owner_get_transform(uint32_t in_owner) const {
	RETURN_VALUE_IF(!shapes.has(in_owner), Transform2D());

	return shapes[in_owner].xform;
}

Object *CollisionObject2D::shape_owner_get_owner(uint32_t in_owner) const {
	RETURN_VALUE_IF(!shapes.has(in_owner), nullptr);

	return ObjectRegistry::get_instance(shapes[in_owner].owner_id);
}

void CollisionObject2D::shape_owner_add_shape(uint32_t in_owner, RequiredParam<Shape2D> in_shape) {
	RETURN_IF(!shapes.has(in_owner));
	EXTRACT_PARAM_OR_FAIL(shape, in_shape);

	ShapeData &sd = shapes[in_owner];
	ShapeData::Shape s;
	s.index = total_subshapes;
	s.shape = shape;
	if (area) {
		PhysicsSystem2D::get_singleton()->area_add_shape(rid, shape->get_rid(), sd.xform, sd.disabled);
	} else {
		PhysicsSystem2D::get_singleton()->body_add_shape(rid, shape->get_rid(), sd.xform, sd.disabled);
	}
	sd.shapes.push_back(s);

	total_subshapes++;
}

int CollisionObject2D::shape_owner_get_shape_count(uint32_t in_owner) const {
	RETURN_VALUE_IF(!shapes.has(in_owner), 0);

	return shapes[in_owner].shapes.size();
}

Ref<Shape2D> CollisionObject2D::shape_owner_get_shape(uint32_t in_owner, int in_shape) const {
	RETURN_VALUE_IF(!shapes.has(in_owner), Ref<Shape2D>());
	RETURN_VALUE_IF_BAD_INDEX(in_shape, shapes[in_owner].shapes.size(), Ref<Shape2D>());

	return shapes[in_owner].shapes[in_shape].shape;
}

int CollisionObject2D::shape_owner_get_shape_index(uint32_t in_owner, int in_shape) const {
	RETURN_VALUE_IF(!shapes.has(in_owner), -1);
	RETURN_VALUE_IF_BAD_INDEX(in_shape, shapes[in_owner].shapes.size(), -1);

	return shapes[in_owner].shapes[in_shape].index;
}

void CollisionObject2D::shape_owner_remove_shape(uint32_t in_owner, int in_shape) {
	RETURN_IF(!shapes.has(in_owner));
	RETURN_IF_BAD_INDEX(in_shape, shapes[in_owner].shapes.size());

	int index_to_remove = shapes[in_owner].shapes[in_shape].index;
	if (area) {
		PhysicsSystem2D::get_singleton()->area_remove_shape(rid, index_to_remove);
	} else {
		PhysicsSystem2D::get_singleton()->body_remove_shape(rid, index_to_remove);
	}

	shapes[in_owner].shapes.remove_at(in_shape);

	for (KeyValue<uint32_t, ShapeData> &E : shapes) {
		for (int i = 0; i < E.value.shapes.size(); i++) {
			if (E.value.shapes[i].index > index_to_remove) {
				E.value.shapes.write[i].index -= 1;
			}
		}
	}

	total_subshapes--;
}

void CollisionObject2D::shape_owner_clear_shapes(uint32_t in_owner) {
	RETURN_IF(!shapes.has(in_owner));

	while (shape_owner_get_shape_count(in_owner) > 0) {
		shape_owner_remove_shape(in_owner, 0);
	}
}

uint32_t CollisionObject2D::shape_find_owner(int in_shape_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_shape_index, total_subshapes, UINT32_MAX);

	for (const KeyValue<uint32_t, ShapeData> &E : shapes) {
		for (int i = 0; i < E.value.shapes.size(); i++) {
			if (E.value.shapes[i].index == in_shape_index) {
				return E.key;
			}
		}
	}

	//in theory it should be unreachable
	RETURN_VALUE_AFTER_ERROR_MSG(UINT32_MAX, "Can't find owner for shape index " + itos(in_shape_index) + ".");
}

void CollisionObject2D::set_pickable(bool in_enabled) {
	if (pickable == in_enabled) {
		return;
	}

	pickable = in_enabled;
	_update_pickable();
}

bool CollisionObject2D::is_pickable() const {
	return pickable;
}

void CollisionObject2D::_input_event_call(Viewport *in_viewport, const Ref<InputEvent> &in_input_event, int in_shape) {
	ORBLIT_VIRTUAL_CALL(_input_event, in_viewport, in_input_event, in_shape);
	emit_signal(SCENE_NAME(input_event), in_viewport, in_input_event, in_shape);
}

void CollisionObject2D::_mouse_enter() {
	ORBLIT_VIRTUAL_CALL(_mouse_enter);
	emit_signal(SCENE_NAME(mouse_entered));
}

void CollisionObject2D::_mouse_exit() {
	ORBLIT_VIRTUAL_CALL(_mouse_exit);
	emit_signal(SCENE_NAME(mouse_exited));
}

void CollisionObject2D::_mouse_shape_enter(int in_shape) {
	ORBLIT_VIRTUAL_CALL(_mouse_shape_enter, in_shape);
	emit_signal(SCENE_NAME(mouse_shape_entered), in_shape);
}

void CollisionObject2D::_mouse_shape_exit(int in_shape) {
	ORBLIT_VIRTUAL_CALL(_mouse_shape_exit, in_shape);
	emit_signal(SCENE_NAME(mouse_shape_exited), in_shape);
}

void CollisionObject2D::set_only_update_transform_changes(bool in_enable) {
	only_update_transform_changes = in_enable;
}

bool CollisionObject2D::is_only_update_transform_changes_enabled() const {
	return only_update_transform_changes;
}

void CollisionObject2D::set_body_mode(PS2DE::BodyMode in_mode) {
	RETURN_IF(area);

	if (body_mode == in_mode) {
		return;
	}

	body_mode = in_mode;

	if (is_inside_stage() && !is_enabled() && (disable_mode == DISABLE_MODE_MAKE_STATIC)) {
		return;
	}

	PhysicsSystem2D::get_singleton()->body_set_mode(rid, in_mode);
}

void CollisionObject2D::_space_changed(const RID &in_new_space) {
}

void CollisionObject2D::_update_pickable() {
	if (!is_inside_stage()) {
		return;
	}

	bool is_pickable = pickable && is_visible_in_stage();
	if (area) {
		PhysicsSystem2D::get_singleton()->area_set_pickable(rid, is_pickable);
	} else {
		PhysicsSystem2D::get_singleton()->body_set_pickable(rid, is_pickable);
	}
}

PackedStringArray CollisionObject2D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity2D::get_configuration_warnings();

	if (shapes.is_empty()) {
		warnings.push_back(RTR("This node has no shape, so it can't collide or interact with other objects.\nConsider adding a CollisionShape2D or CollisionPolygon2D as a child to define its shape."));
	}

	return warnings;
}

void CollisionObject2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_rid"), &CollisionObject2D::get_rid);
	ClassRegistry::bind_method(D_METHOD("set_collision_layer", "layer"), &CollisionObject2D::set_collision_layer);
	ClassRegistry::bind_method(D_METHOD("get_collision_layer"), &CollisionObject2D::get_collision_layer);
	ClassRegistry::bind_method(D_METHOD("set_collision_mask", "mask"), &CollisionObject2D::set_collision_mask);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask"), &CollisionObject2D::get_collision_mask);
	ClassRegistry::bind_method(D_METHOD("set_collision_layer_value", "layer_number", "value"), &CollisionObject2D::set_collision_layer_value);
	ClassRegistry::bind_method(D_METHOD("get_collision_layer_value", "layer_number"), &CollisionObject2D::get_collision_layer_value);
	ClassRegistry::bind_method(D_METHOD("set_collision_mask_value", "layer_number", "value"), &CollisionObject2D::set_collision_mask_value);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask_value", "layer_number"), &CollisionObject2D::get_collision_mask_value);
	ClassRegistry::bind_method(D_METHOD("set_collision_priority", "priority"), &CollisionObject2D::set_collision_priority);
	ClassRegistry::bind_method(D_METHOD("get_collision_priority"), &CollisionObject2D::get_collision_priority);
	ClassRegistry::bind_method(D_METHOD("set_disable_mode", "mode"), &CollisionObject2D::set_disable_mode);
	ClassRegistry::bind_method(D_METHOD("get_disable_mode"), &CollisionObject2D::get_disable_mode);
	ClassRegistry::bind_method(D_METHOD("set_pickable", "enabled"), &CollisionObject2D::set_pickable);
	ClassRegistry::bind_method(D_METHOD("is_pickable"), &CollisionObject2D::is_pickable);
	ClassRegistry::bind_method(D_METHOD("create_shape_owner", "owner"), &CollisionObject2D::create_shape_owner);
	ClassRegistry::bind_method(D_METHOD("remove_shape_owner", "owner_id"), &CollisionObject2D::remove_shape_owner);
	ClassRegistry::bind_method(D_METHOD("get_shape_owners"), &CollisionObject2D::_get_shape_owners);
	ClassRegistry::bind_method(D_METHOD("shape_owner_set_transform", "owner_id", "transform"), &CollisionObject2D::shape_owner_set_transform);
	ClassRegistry::bind_method(D_METHOD("shape_owner_get_transform", "owner_id"), &CollisionObject2D::shape_owner_get_transform);
	ClassRegistry::bind_method(D_METHOD("shape_owner_get_owner", "owner_id"), &CollisionObject2D::shape_owner_get_owner);
	ClassRegistry::bind_method(D_METHOD("shape_owner_set_disabled", "owner_id", "disabled"), &CollisionObject2D::shape_owner_set_disabled);
	ClassRegistry::bind_method(D_METHOD("is_shape_owner_disabled", "owner_id"), &CollisionObject2D::is_shape_owner_disabled);
	ClassRegistry::bind_method(D_METHOD("shape_owner_set_one_way_collision", "owner_id", "enable"), &CollisionObject2D::shape_owner_set_one_way_collision);
	ClassRegistry::bind_method(D_METHOD("is_shape_owner_one_way_collision_enabled", "owner_id"), &CollisionObject2D::is_shape_owner_one_way_collision_enabled);
	ClassRegistry::bind_method(D_METHOD("shape_owner_set_one_way_collision_margin", "owner_id", "margin"), &CollisionObject2D::shape_owner_set_one_way_collision_margin);
	ClassRegistry::bind_method(D_METHOD("get_shape_owner_one_way_collision_margin", "owner_id"), &CollisionObject2D::get_shape_owner_one_way_collision_margin);
	ClassRegistry::bind_method(D_METHOD("get_shape_owner_one_way_collision_direction", "owner_id"), &CollisionObject2D::get_shape_owner_one_way_collision_direction);
	ClassRegistry::bind_method(D_METHOD("shape_owner_set_one_way_collision_direction", "owner_id", "direction"), &CollisionObject2D::shape_owner_set_one_way_collision_direction);
	ClassRegistry::bind_method(D_METHOD("shape_owner_add_shape", "owner_id", "shape"), &CollisionObject2D::shape_owner_add_shape);
	ClassRegistry::bind_method(D_METHOD("shape_owner_get_shape_count", "owner_id"), &CollisionObject2D::shape_owner_get_shape_count);
	ClassRegistry::bind_method(D_METHOD("shape_owner_get_shape", "owner_id", "shape_id"), &CollisionObject2D::shape_owner_get_shape);
	ClassRegistry::bind_method(D_METHOD("shape_owner_get_shape_index", "owner_id", "shape_id"), &CollisionObject2D::shape_owner_get_shape_index);
	ClassRegistry::bind_method(D_METHOD("shape_owner_remove_shape", "owner_id", "shape_id"), &CollisionObject2D::shape_owner_remove_shape);
	ClassRegistry::bind_method(D_METHOD("shape_owner_clear_shapes", "owner_id"), &CollisionObject2D::shape_owner_clear_shapes);
	ClassRegistry::bind_method(D_METHOD("shape_find_owner", "shape_index"), &CollisionObject2D::shape_find_owner);

	ORBLIT_VIRTUAL_BIND(_input_event, "viewport", "event", "shape_idx");
	ORBLIT_VIRTUAL_BIND(_mouse_enter);
	ORBLIT_VIRTUAL_BIND(_mouse_exit);
	ORBLIT_VIRTUAL_BIND(_mouse_shape_enter, "shape_idx");
	ORBLIT_VIRTUAL_BIND(_mouse_shape_exit, "shape_idx");

	ADD_SIGNAL(MethodInfo("input_event", PropertyInfo(Variant::OBJECT, "viewport", PROPERTY_HINT_RESOURCE_TYPE, Entity::get_static_class_name()), PropertyInfo(Variant::OBJECT, "event", PROPERTY_HINT_RESOURCE_TYPE, "InputEvent"), PropertyInfo(Variant::INT, "shape_idx")));
	ADD_SIGNAL(MethodInfo("mouse_entered"));
	ADD_SIGNAL(MethodInfo("mouse_exited"));
	ADD_SIGNAL(MethodInfo("mouse_shape_entered", PropertyInfo(Variant::INT, "shape_idx")));
	ADD_SIGNAL(MethodInfo("mouse_shape_exited", PropertyInfo(Variant::INT, "shape_idx")));

	ADD_PROPERTY(PropertyInfo(Variant::INT, "disable_mode", PROPERTY_HINT_ENUM, "Remove,Make Static,Keep Active"), "set_disable_mode", "get_disable_mode");

	ADD_GROUP("Collision", "collision_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_layer", PROPERTY_HINT_LAYERS_2D_PHYSICS), "set_collision_layer", "get_collision_layer");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_mask", PROPERTY_HINT_LAYERS_2D_PHYSICS), "set_collision_mask", "get_collision_mask");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "collision_priority"), "set_collision_priority", "get_collision_priority");

	ADD_GROUP("Input", "input_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "input_pickable"), "set_pickable", "is_pickable");

	BIND_ENUM_VALUE(DISABLE_MODE_REMOVE);
	BIND_ENUM_VALUE(DISABLE_MODE_MAKE_STATIC);
	BIND_ENUM_VALUE(DISABLE_MODE_KEEP_ACTIVE);
}

CollisionObject2D::CollisionObject2D(RID in_rid, bool in_area) {
	_define_ancestry(AncestralClass::COLLISION_OBJECT_2D);

	rid = in_rid;
	area = in_area;
	pickable = true;
	set_notify_transform(true);
	set_hide_clip_children(true);
	total_subshapes = 0;
	only_update_transform_changes = false;

	if (in_area) {
		PhysicsSystem2D::get_singleton()->area_attach_object_instance_id(rid, get_instance_id());
	} else {
		PhysicsSystem2D::get_singleton()->body_attach_object_instance_id(rid, get_instance_id());
		PhysicsSystem2D::get_singleton()->body_set_mode(rid, body_mode);
	}
}

CollisionObject2D::CollisionObject2D() {
	_define_ancestry(AncestralClass::COLLISION_OBJECT_2D);
	//owner=

	set_notify_transform(true);
}

CollisionObject2D::~CollisionObject2D() {
	RETURN_IF_NULL(PhysicsSystem2D::get_singleton());
	PhysicsSystem2D::get_singleton()->free_rid(rid);
}

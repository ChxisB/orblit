/**************************************************************************/
/*  collision_object_spatial.cpp                                               */

#include "collision_object_spatial.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/mesh.h"
#include "scene/resources/spatial/shape_spatial.h"
#include "scene/stage/stage.h"
#include "systems/physics_spatial/physics_system_spatial.h"
#include "systems/rendering/rendering_system.h"

void CollisionObject3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (_are_collision_shapes_visible()) {
				debug_shape_old_transform = get_global_transform();
				for (const KeyValue<uint32_t, ShapeData> &E : shapes) {
					debug_shapes_to_update.insert(E.key);
				}
				_update_debug_shapes();
			}
#ifdef TOOLS_ENABLED
			if (Engine::get_singleton()->is_editor_hint()) {
				set_notify_local_transform(true); // Used for warnings and only in editor.
			}
#endif
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			if (debug_shapes_count > 0) {
				_clear_debug_shapes();
			}
		} break;

		case NOTIFICATION_ENTER_WORLD: {
			if (area) {
				PhysicsSystem3D::get_singleton()->area_set_transform(rid, get_global_transform());
			} else {
				PhysicsSystem3D::get_singleton()->body_set_state(rid, PS3DE::BODY_STATE_TRANSFORM, get_global_transform());
			}

			bool disabled = !is_enabled();

			if (disabled && (disable_mode != DISABLE_MODE_REMOVE)) {
				_apply_disabled();
			}

			if (!disabled || (disable_mode != DISABLE_MODE_REMOVE)) {
				Ref<World3D> world_ref = get_world_3d();
				RETURN_IF(world_ref.is_null());
				RID space = world_ref->get_space();
				if (area) {
					PhysicsSystem3D::get_singleton()->area_set_space(rid, space);
				} else {
					PhysicsSystem3D::get_singleton()->body_set_space(rid, space);
				}
				_space_changed(space);
			}

			_update_pickable();
		} break;

		case NOTIFICATION_LOCAL_TRANSFORM_CHANGED: {
			update_configuration_warnings();
		} break;

		case NOTIFICATION_TRANSFORM_CHANGED: {
			if (only_update_transform_changes) {
				return;
			}

			if (area) {
				PhysicsSystem3D::get_singleton()->area_set_transform(rid, get_global_transform());
			} else {
				PhysicsSystem3D::get_singleton()->body_set_state(rid, PS3DE::BODY_STATE_TRANSFORM, get_global_transform());
			}

			_on_transform_changed();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			_update_pickable();
		} break;

		case NOTIFICATION_EXIT_WORLD: {
			bool disabled = !is_enabled();

			if (!disabled || (disable_mode != DISABLE_MODE_REMOVE)) {
				if (callback_lock > 0) {
					PRINT_ERROR("Removing a CollisionObject node during a physics callback is not allowed and will cause undesired behavior. Remove with call_deferred() instead.");
				} else {
					if (area) {
						PhysicsSystem3D::get_singleton()->area_set_space(rid, RID());
					} else {
						PhysicsSystem3D::get_singleton()->body_set_space(rid, RID());
					}
					_space_changed(RID());
				}
			}

			if (disabled && (disable_mode != DISABLE_MODE_REMOVE)) {
				_apply_enabled();
			}
		} break;

		case NOTIFICATION_DISABLED: {
			_apply_disabled();
		} break;

		case NOTIFICATION_ENABLED: {
			_apply_enabled();
		} break;
	}
}

void CollisionObject3D::set_collision_layer(uint32_t in_layer) {
	collision_layer = in_layer;
	if (area) {
		PhysicsSystem3D::get_singleton()->area_set_collision_layer(get_rid(), in_layer);
	} else {
		PhysicsSystem3D::get_singleton()->body_set_collision_layer(get_rid(), in_layer);
	}
}

uint32_t CollisionObject3D::get_collision_layer() const {
	return collision_layer;
}

void CollisionObject3D::set_collision_mask(uint32_t in_mask_arg) {
	collision_mask = in_mask_arg;
	if (area) {
		PhysicsSystem3D::get_singleton()->area_set_collision_mask(get_rid(), in_mask_arg);
	} else {
		PhysicsSystem3D::get_singleton()->body_set_collision_mask(get_rid(), in_mask_arg);
	}
}

uint32_t CollisionObject3D::get_collision_mask() const {
	return collision_mask;
}

void CollisionObject3D::set_collision_layer_value(int in_layer_number, bool in_value) {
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

bool CollisionObject3D::get_collision_layer_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 32, false, "Collision layer number must be between 1 and 32 inclusive.");
	return get_collision_layer() & (1 << (in_layer_number - 1));
}

void CollisionObject3D::set_collision_mask_value(int in_layer_number, bool in_value) {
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

bool CollisionObject3D::get_collision_mask_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 32, false, "Collision layer number must be between 1 and 32 inclusive.");
	return get_collision_mask() & (1 << (in_layer_number - 1));
}

void CollisionObject3D::set_collision_priority(real_t in_priority) {
	collision_priority = in_priority;
	if (!area) {
		PhysicsSystem3D::get_singleton()->body_set_collision_priority(get_rid(), in_priority);
	}
}

real_t CollisionObject3D::get_collision_priority() const {
	return collision_priority;
}

void CollisionObject3D::set_disable_mode(DisableMode in_mode) {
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

CollisionObject3D::DisableMode CollisionObject3D::get_disable_mode() const {
	return disable_mode;
}

void CollisionObject3D::_apply_disabled() {
	switch (disable_mode) {
		case DISABLE_MODE_REMOVE: {
			if (is_inside_stage()) {
				if (callback_lock > 0) {
					PRINT_ERROR("Disabling a CollisionObject node during a physics callback is not allowed and will cause undesired behavior. Disable with call_deferred() instead.");
				} else {
					if (area) {
						PhysicsSystem3D::get_singleton()->area_set_space(rid, RID());
					} else {
						PhysicsSystem3D::get_singleton()->body_set_space(rid, RID());
					}
					_space_changed(RID());
				}
			}
		} break;

		case DISABLE_MODE_MAKE_STATIC: {
			if (!area && (body_mode != PS3DE::BODY_MODE_STATIC)) {
				PhysicsSystem3D::get_singleton()->body_set_mode(rid, PS3DE::BODY_MODE_STATIC);
			}
		} break;

		case DISABLE_MODE_KEEP_ACTIVE: {
			// Nothing to do.
		} break;
	}
}

void CollisionObject3D::_apply_enabled() {
	switch (disable_mode) {
		case DISABLE_MODE_REMOVE: {
			if (is_inside_stage()) {
				RID space = get_world_3d()->get_space();
				if (area) {
					PhysicsSystem3D::get_singleton()->area_set_space(rid, space);
				} else {
					PhysicsSystem3D::get_singleton()->body_set_space(rid, space);
				}
				_space_changed(space);
			}
		} break;

		case DISABLE_MODE_MAKE_STATIC: {
			if (!area && (body_mode != PS3DE::BODY_MODE_STATIC)) {
				PhysicsSystem3D::get_singleton()->body_set_mode(rid, body_mode);
			}
		} break;

		case DISABLE_MODE_KEEP_ACTIVE: {
			// Nothing to do.
		} break;
	}
}

void CollisionObject3D::_input_event_call(Camera3D *in_camera, const Ref<InputEvent> &in_input_event, const Vector3 &in_pos_arg, const Vector3 &in_normal, int in_shape) {
	ORBLIT_VIRTUAL_CALL(_input_event, in_camera, in_input_event, in_pos_arg, in_normal, in_shape);
	emit_signal(SCENE_NAME(input_event), in_camera, in_input_event, in_pos_arg, in_normal, in_shape);
}

void CollisionObject3D::_mouse_enter() {
	ORBLIT_VIRTUAL_CALL(_mouse_enter);
	emit_signal(SCENE_NAME(mouse_entered));
}

void CollisionObject3D::_mouse_exit() {
	ORBLIT_VIRTUAL_CALL(_mouse_exit);
	emit_signal(SCENE_NAME(mouse_exited));
}

void CollisionObject3D::set_body_mode(PS3DE::BodyMode in_mode) {
	RETURN_IF(area);

	if (body_mode == in_mode) {
		return;
	}

	body_mode = in_mode;

	if (is_inside_stage() && !is_enabled() && (disable_mode == DISABLE_MODE_MAKE_STATIC)) {
		return;
	}

	PhysicsSystem3D::get_singleton()->body_set_mode(rid, in_mode);
}

void CollisionObject3D::_space_changed(const RID &in_new_space) {
}

void CollisionObject3D::set_only_update_transform_changes(bool in_enable) {
	only_update_transform_changes = in_enable;
}

bool CollisionObject3D::is_only_update_transform_changes_enabled() const {
	return only_update_transform_changes;
}

void CollisionObject3D::_update_pickable() {
	if (!is_inside_stage()) {
		return;
	}

	bool pickable = ray_pickable && is_visible_in_stage();
	if (area) {
		PhysicsSystem3D::get_singleton()->area_set_ray_pickable(rid, pickable);
	} else {
		PhysicsSystem3D::get_singleton()->body_set_ray_pickable(rid, pickable);
	}
}

bool CollisionObject3D::_are_collision_shapes_visible() {
	return is_inside_stage() && PhysicsSystem3D::get_singleton()->debug_is_enabled() && !Engine::get_singleton()->is_editor_hint();
}

void CollisionObject3D::_update_shape_data(uint32_t in_owner) {
	if (_are_collision_shapes_visible()) {
		if (debug_shapes_to_update.is_empty()) {
			member_callable(this, &CollisionObject3D::_update_debug_shapes).call_deferred();
		}
		debug_shapes_to_update.insert(in_owner);
	}
}

void CollisionObject3D::_shape_changed(const Ref<Shape3D> &in_shape) {
	for (KeyValue<uint32_t, ShapeData> &E : shapes) {
		ShapeData &shapedata = E.value;
		ShapeData::ShapeBase *shape_bases = shapedata.shapes.ptrw();
		for (int i = 0; i < shapedata.shapes.size(); i++) {
			ShapeData::ShapeBase &s = shape_bases[i];
			if (s.shape == in_shape && s.debug_shape.is_valid()) {
				Ref<Mesh> mesh = s.shape->get_debug_mesh();
				RS::get_singleton()->instance_set_base(s.debug_shape, mesh->get_rid());
			}
		}
	}
}

void CollisionObject3D::_update_debug_shapes() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());

	if (!is_inside_stage()) {
		debug_shapes_to_update.clear();
		return;
	}

	for (const uint32_t &shapedata_idx : debug_shapes_to_update) {
		if (shapes.has(shapedata_idx)) {
			ShapeData &shapedata = shapes[shapedata_idx];
			ShapeData::ShapeBase *shape_bases = shapedata.shapes.ptrw();
			for (int i = 0; i < shapedata.shapes.size(); i++) {
				ShapeData::ShapeBase &s = shape_bases[i];
				if (s.shape.is_null() || shapedata.disabled) {
					if (s.debug_shape.is_valid()) {
						RS::get_singleton()->free_rid(s.debug_shape);
						s.debug_shape = RID();
						--debug_shapes_count;
					}
					continue;
				}

				if (s.debug_shape.is_null()) {
					s.debug_shape = RS::get_singleton()->instance_create();
					RS::get_singleton()->instance_set_scenario(s.debug_shape, get_world_3d()->get_scenario());
					s.shape->connect_changed(member_callable(this, &CollisionObject3D::_shape_changed).bind(s.shape), CONNECT_DEFERRED);
					++debug_shapes_count;
				}

				Ref<Mesh> mesh = s.shape->get_debug_mesh();
				RS::get_singleton()->instance_set_base(s.debug_shape, mesh->get_rid());
				RS::get_singleton()->instance_set_transform(s.debug_shape, get_global_transform() * shapedata.xform);
			}
		}
	}
	debug_shapes_to_update.clear();
}

void CollisionObject3D::_clear_debug_shapes() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());

	for (KeyValue<uint32_t, ShapeData> &E : shapes) {
		ShapeData &shapedata = E.value;
		ShapeData::ShapeBase *shape_bases = shapedata.shapes.ptrw();
		for (int i = 0; i < shapedata.shapes.size(); i++) {
			ShapeData::ShapeBase &s = shape_bases[i];
			if (s.debug_shape.is_valid()) {
				RS::get_singleton()->free_rid(s.debug_shape);
				s.debug_shape = RID();
				if (s.shape.is_valid()) {
					s.shape->disconnect_changed(member_callable(this, &CollisionObject3D::_update_shape_data));
				}
			}
		}
	}
	debug_shapes_count = 0;
}

void CollisionObject3D::_physics_debug_changed() {
	if (_are_collision_shapes_visible()) {
		for (const KeyValue<uint32_t, ShapeData> &E : shapes) {
			debug_shapes_to_update.insert(E.key);
		}
		_update_debug_shapes();
	} else {
		_clear_debug_shapes();
	}
}

void CollisionObject3D::_set_debug_shapes_transform(const Transform3D &in_body_transform) {
	for (const KeyValue<uint32_t, ShapeData> &E : shapes) {
		const ShapeData &shapedata = E.value;
		if (shapedata.disabled) {
			continue; // If disabled then there are no debug shapes to update.
		}
		const ShapeData::ShapeBase *shape_bases = shapedata.shapes.ptr();
		for (int i = 0; i < shapedata.shapes.size(); i++) {
			if (shape_bases[i].debug_shape.is_null()) {
				continue;
			}
			RS::get_singleton()->instance_set_transform(shape_bases[i].debug_shape, in_body_transform * shapedata.xform);
		}
	}
}

void CollisionObject3D::_on_transform_changed() {
	if (debug_shapes_count > 0 && !debug_shape_old_transform.is_equal_approx(get_global_transform())) {
		debug_shape_old_transform = get_global_transform();
		// With interpolation on, fti_update_systems_xform sends the transform each frame.
		if (!get_stage()->is_physics_interpolation_enabled()) {
			_set_debug_shapes_transform(debug_shape_old_transform);
		}
	}
}

void CollisionObject3D::fti_update_systems_xform() {
	if (debug_shapes_count > 0) {
		_set_debug_shapes_transform(_get_cached_global_transform_interpolated());
	}
	Entity3D::fti_update_systems_xform();
}

void CollisionObject3D::set_ray_pickable(bool in_ray_pickable) {
	ray_pickable = in_ray_pickable;
	_update_pickable();
}

bool CollisionObject3D::is_ray_pickable() const {
	return ray_pickable;
}

void CollisionObject3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_collision_layer", "layer"), &CollisionObject3D::set_collision_layer);
	ClassRegistry::bind_method(D_METHOD("get_collision_layer"), &CollisionObject3D::get_collision_layer);
	ClassRegistry::bind_method(D_METHOD("set_collision_mask", "mask"), &CollisionObject3D::set_collision_mask);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask"), &CollisionObject3D::get_collision_mask);
	ClassRegistry::bind_method(D_METHOD("set_collision_layer_value", "layer_number", "value"), &CollisionObject3D::set_collision_layer_value);
	ClassRegistry::bind_method(D_METHOD("get_collision_layer_value", "layer_number"), &CollisionObject3D::get_collision_layer_value);
	ClassRegistry::bind_method(D_METHOD("set_collision_mask_value", "layer_number", "value"), &CollisionObject3D::set_collision_mask_value);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask_value", "layer_number"), &CollisionObject3D::get_collision_mask_value);
	ClassRegistry::bind_method(D_METHOD("set_collision_priority", "priority"), &CollisionObject3D::set_collision_priority);
	ClassRegistry::bind_method(D_METHOD("get_collision_priority"), &CollisionObject3D::get_collision_priority);
	ClassRegistry::bind_method(D_METHOD("set_disable_mode", "mode"), &CollisionObject3D::set_disable_mode);
	ClassRegistry::bind_method(D_METHOD("get_disable_mode"), &CollisionObject3D::get_disable_mode);
	ClassRegistry::bind_method(D_METHOD("set_ray_pickable", "ray_pickable"), &CollisionObject3D::set_ray_pickable);
	ClassRegistry::bind_method(D_METHOD("is_ray_pickable"), &CollisionObject3D::is_ray_pickable);
	ClassRegistry::bind_method(D_METHOD("set_capture_input_on_drag", "enable"), &CollisionObject3D::set_capture_input_on_drag);
	ClassRegistry::bind_method(D_METHOD("get_capture_input_on_drag"), &CollisionObject3D::get_capture_input_on_drag);
	ClassRegistry::bind_method(D_METHOD("get_rid"), &CollisionObject3D::get_rid);
	ClassRegistry::bind_method(D_METHOD("create_shape_owner", "owner"), &CollisionObject3D::create_shape_owner);
	ClassRegistry::bind_method(D_METHOD("remove_shape_owner", "owner_id"), &CollisionObject3D::remove_shape_owner);
	ClassRegistry::bind_method(D_METHOD("get_shape_owners"), &CollisionObject3D::_get_shape_owners);
	ClassRegistry::bind_method(D_METHOD("shape_owner_set_transform", "owner_id", "transform"), &CollisionObject3D::shape_owner_set_transform);
	ClassRegistry::bind_method(D_METHOD("shape_owner_get_transform", "owner_id"), &CollisionObject3D::shape_owner_get_transform);
	ClassRegistry::bind_method(D_METHOD("shape_owner_get_owner", "owner_id"), &CollisionObject3D::shape_owner_get_owner);
	ClassRegistry::bind_method(D_METHOD("shape_owner_set_disabled", "owner_id", "disabled"), &CollisionObject3D::shape_owner_set_disabled);
	ClassRegistry::bind_method(D_METHOD("is_shape_owner_disabled", "owner_id"), &CollisionObject3D::is_shape_owner_disabled);
	ClassRegistry::bind_method(D_METHOD("shape_owner_add_shape", "owner_id", "shape"), &CollisionObject3D::shape_owner_add_shape);
	ClassRegistry::bind_method(D_METHOD("shape_owner_get_shape_count", "owner_id"), &CollisionObject3D::shape_owner_get_shape_count);
	ClassRegistry::bind_method(D_METHOD("shape_owner_get_shape", "owner_id", "shape_id"), &CollisionObject3D::shape_owner_get_shape);
	ClassRegistry::bind_method(D_METHOD("shape_owner_get_shape_index", "owner_id", "shape_id"), &CollisionObject3D::shape_owner_get_shape_index);
	ClassRegistry::bind_method(D_METHOD("shape_owner_remove_shape", "owner_id", "shape_id"), &CollisionObject3D::shape_owner_remove_shape);
	ClassRegistry::bind_method(D_METHOD("shape_owner_clear_shapes", "owner_id"), &CollisionObject3D::shape_owner_clear_shapes);
	ClassRegistry::bind_method(D_METHOD("shape_find_owner", "shape_index"), &CollisionObject3D::shape_find_owner);

	ORBLIT_VIRTUAL_BIND(_input_event, "camera", "event", "event_position", "normal", "shape_idx");
	ORBLIT_VIRTUAL_BIND(_mouse_enter);
	ORBLIT_VIRTUAL_BIND(_mouse_exit);

	ADD_SIGNAL(MethodInfo("input_event", PropertyInfo(Variant::OBJECT, "camera", PROPERTY_HINT_RESOURCE_TYPE, Entity::get_static_class_name()), PropertyInfo(Variant::OBJECT, "event", PROPERTY_HINT_RESOURCE_TYPE, "InputEvent"), PropertyInfo(Variant::VECTOR3, "event_position"), PropertyInfo(Variant::VECTOR3, "normal"), PropertyInfo(Variant::INT, "shape_idx")));
	ADD_SIGNAL(MethodInfo("mouse_entered"));
	ADD_SIGNAL(MethodInfo("mouse_exited"));

	ADD_PROPERTY(PropertyInfo(Variant::INT, "disable_mode", PROPERTY_HINT_ENUM, "Remove,Make Static,Keep Active"), "set_disable_mode", "get_disable_mode");

	ADD_GROUP("Collision", "collision_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_layer", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_layer", "get_collision_layer");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_mask", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_mask", "get_collision_mask");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "collision_priority"), "set_collision_priority", "get_collision_priority");

	ADD_GROUP("Input", "input_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "input_ray_pickable"), "set_ray_pickable", "is_ray_pickable");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "input_capture_on_drag"), "set_capture_input_on_drag", "get_capture_input_on_drag");

	BIND_ENUM_VALUE(DISABLE_MODE_REMOVE);
	BIND_ENUM_VALUE(DISABLE_MODE_MAKE_STATIC);
	BIND_ENUM_VALUE(DISABLE_MODE_KEEP_ACTIVE);
}

uint32_t CollisionObject3D::create_shape_owner(Object *in_owner) {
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

void CollisionObject3D::remove_shape_owner(uint32_t owner) {
	RETURN_IF(!shapes.has(owner));

	shape_owner_clear_shapes(owner);

	shapes.erase(owner);
}

void CollisionObject3D::shape_owner_set_disabled(uint32_t in_owner, bool in_disabled) {
	RETURN_IF(!shapes.has(in_owner));

	ShapeData &sd = shapes[in_owner];
	if (sd.disabled == in_disabled) {
		return;
	}
	sd.disabled = in_disabled;

	for (int i = 0; i < sd.shapes.size(); i++) {
		if (area) {
			PhysicsSystem3D::get_singleton()->area_set_shape_disabled(rid, sd.shapes[i].index, in_disabled);
		} else {
			PhysicsSystem3D::get_singleton()->body_set_shape_disabled(rid, sd.shapes[i].index, in_disabled);
		}
	}
	_update_shape_data(in_owner);
}

bool CollisionObject3D::is_shape_owner_disabled(uint32_t in_owner) const {
	RETURN_VALUE_IF(!shapes.has(in_owner), false);

	return shapes[in_owner].disabled;
}

void CollisionObject3D::get_shape_owners(List<uint32_t> *out_owners_arg) {
	for (const KeyValue<uint32_t, ShapeData> &E : shapes) {
		out_owners_arg->push_back(E.key);
	}
}

PackedInt32Array CollisionObject3D::_get_shape_owners() {
	PackedInt32Array ret;
	for (const KeyValue<uint32_t, ShapeData> &E : shapes) {
		ret.push_back(E.key);
	}

	return ret;
}

void CollisionObject3D::shape_owner_set_transform(uint32_t in_owner, const Transform3D &in_transform) {
	RETURN_IF(!shapes.has(in_owner));

	ShapeData &sd = shapes[in_owner];
	sd.xform = in_transform;
	for (int i = 0; i < sd.shapes.size(); i++) {
		if (area) {
			PhysicsSystem3D::get_singleton()->area_set_shape_transform(rid, sd.shapes[i].index, in_transform);
		} else {
			PhysicsSystem3D::get_singleton()->body_set_shape_transform(rid, sd.shapes[i].index, in_transform);
		}
	}

	_update_shape_data(in_owner);
}
Transform3D CollisionObject3D::shape_owner_get_transform(uint32_t in_owner) const {
	RETURN_VALUE_IF(!shapes.has(in_owner), Transform3D());

	return shapes[in_owner].xform;
}

Object *CollisionObject3D::shape_owner_get_owner(uint32_t in_owner) const {
	RETURN_VALUE_IF(!shapes.has(in_owner), nullptr);

	return ObjectRegistry::get_instance(shapes[in_owner].owner_id);
}

void CollisionObject3D::shape_owner_add_shape(uint32_t in_owner, RequiredParam<Shape3D> in_shape) {
	RETURN_IF(!shapes.has(in_owner));
	EXTRACT_PARAM_OR_FAIL(shape, in_shape);

	ShapeData &sd = shapes[in_owner];
	ShapeData::ShapeBase s;
	s.index = total_subshapes;
	s.shape = shape;

	if (area) {
		PhysicsSystem3D::get_singleton()->area_add_shape(rid, shape->get_rid(), sd.xform, sd.disabled);
	} else {
		PhysicsSystem3D::get_singleton()->body_add_shape(rid, shape->get_rid(), sd.xform, sd.disabled);
	}
	sd.shapes.push_back(s);

	total_subshapes++;

	_update_shape_data(in_owner);
	update_gizmos();
}

int CollisionObject3D::shape_owner_get_shape_count(uint32_t in_owner) const {
	RETURN_VALUE_IF(!shapes.has(in_owner), 0);

	return shapes[in_owner].shapes.size();
}

Ref<Shape3D> CollisionObject3D::shape_owner_get_shape(uint32_t in_owner, int in_shape) const {
	RETURN_VALUE_IF(!shapes.has(in_owner), Ref<Shape3D>());
	RETURN_VALUE_IF_BAD_INDEX(in_shape, shapes[in_owner].shapes.size(), Ref<Shape3D>());

	return shapes[in_owner].shapes[in_shape].shape;
}

int CollisionObject3D::shape_owner_get_shape_index(uint32_t in_owner, int in_shape) const {
	RETURN_VALUE_IF(!shapes.has(in_owner), -1);
	RETURN_VALUE_IF_BAD_INDEX(in_shape, shapes[in_owner].shapes.size(), -1);

	return shapes[in_owner].shapes[in_shape].index;
}

void CollisionObject3D::shape_owner_remove_shape(uint32_t in_owner, int in_shape) {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RETURN_IF(!shapes.has(in_owner));
	RETURN_IF_BAD_INDEX(in_shape, shapes[in_owner].shapes.size());

	ShapeData::ShapeBase &s = shapes[in_owner].shapes.write[in_shape];
	int index_to_remove = s.index;

	if (area) {
		PhysicsSystem3D::get_singleton()->area_remove_shape(rid, index_to_remove);
	} else {
		PhysicsSystem3D::get_singleton()->body_remove_shape(rid, index_to_remove);
	}

	if (s.debug_shape.is_valid()) {
		RS::get_singleton()->free_rid(s.debug_shape);
		if (s.shape.is_valid()) {
			s.shape->disconnect_changed(member_callable(this, &CollisionObject3D::_shape_changed));
		}
		--debug_shapes_count;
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

void CollisionObject3D::shape_owner_clear_shapes(uint32_t in_owner) {
	RETURN_IF(!shapes.has(in_owner));

	while (shape_owner_get_shape_count(in_owner) > 0) {
		shape_owner_remove_shape(in_owner, 0);
	}

	update_gizmos();
}

uint32_t CollisionObject3D::shape_find_owner(int in_shape_index) const {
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

CollisionObject3D::CollisionObject3D(RID in_rid, bool in_area) {
	rid = in_rid;
	area = in_area;
	set_notify_transform(true);
	_define_ancestry(AncestralClass::COLLISION_OBJECT_3D);

	if (in_area) {
		PhysicsSystem3D::get_singleton()->area_attach_object_instance_id(rid, get_instance_id());
	} else {
		PhysicsSystem3D::get_singleton()->body_attach_object_instance_id(rid, get_instance_id());
		PhysicsSystem3D::get_singleton()->body_set_mode(rid, body_mode);
	}

#ifdef DEBUG_ENABLED
	PhysicsSystem3D::get_singleton()->connect("_debug_changed", member_callable(this, &CollisionObject3D::_physics_debug_changed));
#endif
}

void CollisionObject3D::set_capture_input_on_drag(bool in_capture) {
	capture_input_on_drag = in_capture;
}

bool CollisionObject3D::get_capture_input_on_drag() const {
	return capture_input_on_drag;
}

PackedStringArray CollisionObject3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity3D::get_configuration_warnings();

	if (shapes.is_empty()) {
		warnings.push_back(RTR("This node has no shape, so it can't collide or interact with other objects.\nConsider adding a CollisionShape3D or CollisionPolygon3D as a child to define its shape."));
	}

	Vector3 scale = get_transform().get_basis().get_scale();
	if (!(Math::is_zero_approx(scale.x - scale.y) && Math::is_zero_approx(scale.y - scale.z))) {
		warnings.push_back(RTR("With a non-uniform scale this node will probably not function as expected.\nPlease make its scale uniform (i.e. the same on all axes), and change the size in children collision shapes instead."));
	}

	return warnings;
}

CollisionObject3D::CollisionObject3D() {
	_define_ancestry(AncestralClass::COLLISION_OBJECT_3D);

	set_notify_transform(true);
	//owner=

	//set_transform_notify(true);
}

CollisionObject3D::~CollisionObject3D() {
	RETURN_IF_NULL(PhysicsSystem3D::get_singleton());
	PhysicsSystem3D::get_singleton()->free_rid(rid);
}

/**************************************************************************/
/*  area_planar.cpp                                                           */

#include "area_planar.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "systems/audio/audio_system.h"
#include "systems/physics_planar/physics_system_planar.h"

void Area2D::set_gravity_space_override_mode(SpaceOverride in_mode) {
	gravity_space_override = in_mode;
	PhysicsSystem2D::get_singleton()->area_set_param(get_rid(), PS2DE::AREA_PARAM_GRAVITY_OVERRIDE_MODE, in_mode);
}

Area2D::SpaceOverride Area2D::get_gravity_space_override_mode() const {
	return gravity_space_override;
}

void Area2D::set_gravity_is_point(bool in_enabled) {
	gravity_is_point = in_enabled;
	PhysicsSystem2D::get_singleton()->area_set_param(get_rid(), PS2DE::AREA_PARAM_GRAVITY_IS_POINT, in_enabled);
}

bool Area2D::is_gravity_a_point() const {
	return gravity_is_point;
}

void Area2D::set_gravity_point_unit_distance(real_t in_scale) {
	gravity_point_unit_distance = in_scale;
	PhysicsSystem2D::get_singleton()->area_set_param(get_rid(), PS2DE::AREA_PARAM_GRAVITY_POINT_UNIT_DISTANCE, in_scale);
}

real_t Area2D::get_gravity_point_unit_distance() const {
	return gravity_point_unit_distance;
}

void Area2D::set_gravity_point_center(const Vector2 &in_center) {
	gravity_vec = in_center;
	PhysicsSystem2D::get_singleton()->area_set_param(get_rid(), PS2DE::AREA_PARAM_GRAVITY_VECTOR, in_center);
}

const Vector2 &Area2D::get_gravity_point_center() const {
	return gravity_vec;
}

void Area2D::set_gravity_direction(const Vector2 &in_direction) {
	gravity_vec = in_direction;
	PhysicsSystem2D::get_singleton()->area_set_param(get_rid(), PS2DE::AREA_PARAM_GRAVITY_VECTOR, in_direction);
}

const Vector2 &Area2D::get_gravity_direction() const {
	return gravity_vec;
}

void Area2D::set_gravity(real_t in_gravity) {
	gravity = in_gravity;
	PhysicsSystem2D::get_singleton()->area_set_param(get_rid(), PS2DE::AREA_PARAM_GRAVITY, in_gravity);
}

real_t Area2D::get_gravity() const {
	return gravity;
}

void Area2D::set_linear_damp_space_override_mode(SpaceOverride in_mode) {
	linear_damp_space_override = in_mode;
	PhysicsSystem2D::get_singleton()->area_set_param(get_rid(), PS2DE::AREA_PARAM_LINEAR_DAMP_OVERRIDE_MODE, in_mode);
}

Area2D::SpaceOverride Area2D::get_linear_damp_space_override_mode() const {
	return linear_damp_space_override;
}

void Area2D::set_angular_damp_space_override_mode(SpaceOverride in_mode) {
	angular_damp_space_override = in_mode;
	PhysicsSystem2D::get_singleton()->area_set_param(get_rid(), PS2DE::AREA_PARAM_ANGULAR_DAMP_OVERRIDE_MODE, in_mode);
}

Area2D::SpaceOverride Area2D::get_angular_damp_space_override_mode() const {
	return angular_damp_space_override;
}

void Area2D::set_linear_damp(real_t in_linear_damp) {
	linear_damp = in_linear_damp;
	PhysicsSystem2D::get_singleton()->area_set_param(get_rid(), PS2DE::AREA_PARAM_LINEAR_DAMP, in_linear_damp);
}

real_t Area2D::get_linear_damp() const {
	return linear_damp;
}

void Area2D::set_angular_damp(real_t in_angular_damp) {
	angular_damp = in_angular_damp;
	PhysicsSystem2D::get_singleton()->area_set_param(get_rid(), PS2DE::AREA_PARAM_ANGULAR_DAMP, in_angular_damp);
}

real_t Area2D::get_angular_damp() const {
	return angular_damp;
}

void Area2D::set_priority(int in_priority) {
	priority = in_priority;
	PhysicsSystem2D::get_singleton()->area_set_param(get_rid(), PS2DE::AREA_PARAM_PRIORITY, in_priority);
}

int Area2D::get_priority() const {
	return priority;
}

void Area2D::_body_enter_tree(ObjectID in_id_arg) {
	Object *obj = ObjectRegistry::get_instance(in_id_arg);
	Entity *node = Object::cast_to<Entity>(obj);
	RETURN_IF_NULL(node);

	HashMap<ObjectID, BodyState>::Iterator E = body_map.find(in_id_arg);
	RETURN_IF(!E);
	RETURN_IF(E->value.in_tree);

	E->value.in_tree = true;
	emit_signal(SCENE_NAME(body_entered), node);
	for (int i = 0; i < E->value.shapes.size(); i++) {
		emit_signal(SCENE_NAME(body_shape_entered), E->value.rid, node, E->value.shapes[i].body_shape, E->value.shapes[i].area_shape);
	}
}

void Area2D::_body_exit_tree(ObjectID in_id_arg) {
	Object *obj = ObjectRegistry::get_instance(in_id_arg);
	Entity *node = Object::cast_to<Entity>(obj);
	RETURN_IF_NULL(node);
	HashMap<ObjectID, BodyState>::Iterator E = body_map.find(in_id_arg);
	RETURN_IF(!E);
	RETURN_IF(!E->value.in_tree);
	E->value.in_tree = false;
	emit_signal(SCENE_NAME(body_exited), node);
	for (int i = 0; i < E->value.shapes.size(); i++) {
		emit_signal(SCENE_NAME(body_shape_exited), E->value.rid, node, E->value.shapes[i].body_shape, E->value.shapes[i].area_shape);
	}
}

void Area2D::_body_inout(int in_status, const RID &in_body, ObjectID in_instance, int in_body_shape, int in_area_shape) {
	bool body_in = in_status == PS2DE::AREA_BODY_ADDED;
	ObjectID objid = in_instance;

	// Exit early if instance is invalid.
	if (objid.is_null()) {
		// Emit the appropriate signals.
		lock_callback();
		locked = true;
		if (body_in) {
			emit_signal(SCENE_NAME(body_shape_entered), in_body, (Entity *)nullptr, in_body_shape, in_area_shape);
		} else {
			emit_signal(SCENE_NAME(body_shape_exited), in_body, (Entity *)nullptr, in_body_shape, in_area_shape);
		}
		locked = false;
		unlock_callback();
		return;
	}

	Object *obj = ObjectRegistry::get_instance(objid);
	Entity *node = Object::cast_to<Entity>(obj);

	HashMap<ObjectID, BodyState>::Iterator E = body_map.find(objid);

	if (!body_in && !E) {
		return; //does not exist because it was likely removed from the tree
	}

	lock_callback();
	locked = true;

	if (body_in) {
		if (!E) {
			E = body_map.insert(objid, BodyState());
			E->value.rid = in_body;
			E->value.rc = 0;
			E->value.in_tree = node && node->is_inside_stage();
			if (node) {
				node->connect(SCENE_NAME(stage_entered), member_callable(this, &Area2D::_body_enter_tree).bind(objid));
				node->connect(SCENE_NAME(stage_exiting), member_callable(this, &Area2D::_body_exit_tree).bind(objid));
				if (E->value.in_tree) {
					emit_signal(SCENE_NAME(body_entered), node);
				}
			}
		}
		E->value.rc++;
		if (node) {
			E->value.shapes.insert(ShapePair(in_body_shape, in_area_shape));
		}

		if (!node || E->value.in_tree) {
			emit_signal(SCENE_NAME(body_shape_entered), in_body, node, in_body_shape, in_area_shape);
		}

	} else {
		E->value.rc--;

		if (node) {
			E->value.shapes.erase(ShapePair(in_body_shape, in_area_shape));
		}

		bool in_tree = E->value.in_tree;
		if (E->value.rc == 0) {
			body_map.remove(E);
			if (node) {
				node->disconnect(SCENE_NAME(stage_entered), member_callable(this, &Area2D::_body_enter_tree));
				node->disconnect(SCENE_NAME(stage_exiting), member_callable(this, &Area2D::_body_exit_tree));
				if (in_tree) {
					emit_signal(SCENE_NAME(body_exited), obj);
				}
			}
		}
		if (!node || in_tree) {
			emit_signal(SCENE_NAME(body_shape_exited), in_body, obj, in_body_shape, in_area_shape);
		}
	}

	locked = false;
	unlock_callback();
}

void Area2D::_area_enter_tree(ObjectID in_id_arg) {
	Object *obj = ObjectRegistry::get_instance(in_id_arg);
	Entity *node = Object::cast_to<Entity>(obj);
	RETURN_IF_NULL(node);

	HashMap<ObjectID, AreaState>::Iterator E = area_map.find(in_id_arg);
	RETURN_IF(!E);
	RETURN_IF(E->value.in_tree);

	E->value.in_tree = true;
	emit_signal(SCENE_NAME(area_entered), node);
	for (int i = 0; i < E->value.shapes.size(); i++) {
		emit_signal(SCENE_NAME(area_shape_entered), E->value.rid, node, E->value.shapes[i].area_shape, E->value.shapes[i].self_shape);
	}
}

void Area2D::_area_exit_tree(ObjectID in_id_arg) {
	Object *obj = ObjectRegistry::get_instance(in_id_arg);
	Entity *node = Object::cast_to<Entity>(obj);
	RETURN_IF_NULL(node);
	HashMap<ObjectID, AreaState>::Iterator E = area_map.find(in_id_arg);
	RETURN_IF(!E);
	RETURN_IF(!E->value.in_tree);
	E->value.in_tree = false;
	emit_signal(SCENE_NAME(area_exited), node);
	for (int i = 0; i < E->value.shapes.size(); i++) {
		emit_signal(SCENE_NAME(area_shape_exited), E->value.rid, node, E->value.shapes[i].area_shape, E->value.shapes[i].self_shape);
	}
}

void Area2D::_area_inout(int in_status, const RID &in_area, ObjectID in_instance, int in_area_shape, int in_self_shape) {
	bool area_in = in_status == PS2DE::AREA_BODY_ADDED;
	ObjectID objid = in_instance;

	// Exit early if instance is invalid.
	if (objid.is_null()) {
		// Emit the appropriate signals.
		lock_callback();
		locked = true;
		if (area_in) {
			emit_signal(SCENE_NAME(area_shape_entered), in_area, (Entity *)nullptr, in_area_shape, in_self_shape);
		} else {
			emit_signal(SCENE_NAME(area_shape_exited), in_area, (Entity *)nullptr, in_area_shape, in_self_shape);
		}
		locked = false;
		unlock_callback();
		return;
	}

	Object *obj = ObjectRegistry::get_instance(objid);
	Entity *node = Object::cast_to<Entity>(obj);

	HashMap<ObjectID, AreaState>::Iterator E = area_map.find(objid);

	if (!area_in && !E) {
		return; //likely removed from the tree
	}

	lock_callback();
	locked = true;

	if (area_in) {
		if (!E) {
			E = area_map.insert(objid, AreaState());
			E->value.rid = in_area;
			E->value.rc = 0;
			E->value.in_tree = node && node->is_inside_stage();
			if (node) {
				node->connect(SCENE_NAME(stage_entered), member_callable(this, &Area2D::_area_enter_tree).bind(objid));
				node->connect(SCENE_NAME(stage_exiting), member_callable(this, &Area2D::_area_exit_tree).bind(objid));
				if (E->value.in_tree) {
					emit_signal(SCENE_NAME(area_entered), node);
				}
			}
		}
		E->value.rc++;
		if (node) {
			E->value.shapes.insert(AreaShapePair(in_area_shape, in_self_shape));
		}

		if (!node || E->value.in_tree) {
			emit_signal(SCENE_NAME(area_shape_entered), in_area, node, in_area_shape, in_self_shape);
		}

	} else {
		E->value.rc--;

		if (node) {
			E->value.shapes.erase(AreaShapePair(in_area_shape, in_self_shape));
		}

		bool in_tree = E->value.in_tree;
		if (E->value.rc == 0) {
			area_map.remove(E);
			if (node) {
				node->disconnect(SCENE_NAME(stage_entered), member_callable(this, &Area2D::_area_enter_tree));
				node->disconnect(SCENE_NAME(stage_exiting), member_callable(this, &Area2D::_area_exit_tree));
				if (in_tree) {
					emit_signal(SCENE_NAME(area_exited), obj);
				}
			}
		}
		if (!node || in_tree) {
			emit_signal(SCENE_NAME(area_shape_exited), in_area, obj, in_area_shape, in_self_shape);
		}
	}

	locked = false;
	unlock_callback();
}

void Area2D::_clear_monitoring() {
	RETURN_IF_MSG(locked, "This function can't be used during the in/out signal.");

	{
		HashMap<ObjectID, BodyState> bmcopy(body_map);
		body_map.clear();
		//disconnect all monitored stuff

		for (const KeyValue<ObjectID, BodyState> &E : bmcopy) {
			Object *obj = ObjectRegistry::get_instance(E.key);
			Entity *node = Object::cast_to<Entity>(obj);

			if (!node) { //node may have been deleted in previous frame or at other legitimate point
				continue;
			}

			node->disconnect(SCENE_NAME(stage_entered), member_callable(this, &Area2D::_body_enter_tree));
			node->disconnect(SCENE_NAME(stage_exiting), member_callable(this, &Area2D::_body_exit_tree));

			if (!E.value.in_tree) {
				continue;
			}

			for (int i = 0; i < E.value.shapes.size(); i++) {
				emit_signal(SCENE_NAME(body_shape_exited), E.value.rid, node, E.value.shapes[i].body_shape, E.value.shapes[i].area_shape);
			}

			emit_signal(SCENE_NAME(body_exited), obj);
		}
	}

	{
		HashMap<ObjectID, AreaState> bmcopy(area_map);
		area_map.clear();
		//disconnect all monitored stuff

		for (const KeyValue<ObjectID, AreaState> &E : bmcopy) {
			Object *obj = ObjectRegistry::get_instance(E.key);
			Entity *node = Object::cast_to<Entity>(obj);

			if (!node) { //node may have been deleted in previous frame or at other legitimate point
				continue;
			}

			node->disconnect(SCENE_NAME(stage_entered), member_callable(this, &Area2D::_area_enter_tree));
			node->disconnect(SCENE_NAME(stage_exiting), member_callable(this, &Area2D::_area_exit_tree));

			if (!E.value.in_tree) {
				continue;
			}

			for (int i = 0; i < E.value.shapes.size(); i++) {
				emit_signal(SCENE_NAME(area_shape_exited), E.value.rid, node, E.value.shapes[i].area_shape, E.value.shapes[i].self_shape);
			}

			emit_signal(SCENE_NAME(area_exited), obj);
		}
	}
}

void Area2D::_space_changed(const RID &in_new_space) {
	if (in_new_space.is_null()) {
		_clear_monitoring();
	}
}

void Area2D::set_monitoring(bool in_enable) {
	if (in_enable == monitoring) {
		return;
	}
	RETURN_IF_MSG(locked, "Function blocked during in/out signal. Use set_deferred(\"monitoring\", true/false).");

	monitoring = in_enable;

	if (monitoring) {
		PhysicsSystem2D::get_singleton()->area_set_monitor_callback(get_rid(), member_callable(this, &Area2D::_body_inout));
		PhysicsSystem2D::get_singleton()->area_set_area_monitor_callback(get_rid(), member_callable(this, &Area2D::_area_inout));
	} else {
		PhysicsSystem2D::get_singleton()->area_set_monitor_callback(get_rid(), Callable());
		PhysicsSystem2D::get_singleton()->area_set_area_monitor_callback(get_rid(), Callable());
		_clear_monitoring();
	}
}

bool Area2D::is_monitoring() const {
	return monitoring;
}

void Area2D::set_monitorable(bool in_enable) {
	RETURN_IF_MSG(locked || (is_inside_stage() && PhysicsSystem2D::get_singleton()->is_flushing_queries()), "Function blocked during in/out signal. Use set_deferred(\"monitorable\", true/false).");

	if (in_enable == monitorable) {
		return;
	}

	monitorable = in_enable;

	PhysicsSystem2D::get_singleton()->area_set_monitorable(get_rid(), monitorable);
}

bool Area2D::is_monitorable() const {
	return monitorable;
}

TypedArray<Entity2D> Area2D::get_overlapping_bodies() const {
	TypedArray<Entity2D> ret;
	RETURN_VALUE_IF_MSG(!monitoring, ret, "Can't find overlapping bodies when monitoring is off.");
	ret.resize(body_map.size());
	int idx = 0;
	for (const KeyValue<ObjectID, BodyState> &E : body_map) {
		Object *obj = ObjectRegistry::get_instance(E.key);
		if (obj) {
			ret[idx] = obj;
			idx++;
		}
	}

	ret.resize(idx);
	return ret;
}

TypedArray<Area2D> Area2D::get_overlapping_areas() const {
	TypedArray<Area2D> ret;
	RETURN_VALUE_IF_MSG(!monitoring, ret, "Can't find overlapping areas when monitoring is off.");
	ret.resize(area_map.size());
	int idx = 0;
	for (const KeyValue<ObjectID, AreaState> &E : area_map) {
		Object *obj = ObjectRegistry::get_instance(E.key);
		if (obj) {
			ret[idx] = obj;
			idx++;
		}
	}

	ret.resize(idx);
	return ret;
}

bool Area2D::has_overlapping_bodies() const {
	RETURN_VALUE_IF_MSG(!monitoring, false, "Can't find overlapping bodies when monitoring is off.");
	return !body_map.is_empty();
}

bool Area2D::has_overlapping_areas() const {
	RETURN_VALUE_IF_MSG(!monitoring, false, "Can't find overlapping areas when monitoring is off.");
	return !area_map.is_empty();
}

bool Area2D::overlaps_area(RequiredParam<Entity> in_area) const {
	EXTRACT_PARAM_OR_FAIL_V(check_area, in_area, false);
	HashMap<ObjectID, AreaState>::ConstIterator E = area_map.find(check_area->get_instance_id());
	if (!E) {
		return false;
	}
	return E->value.in_tree;
}

bool Area2D::overlaps_body(RequiredParam<Entity> in_body) const {
	EXTRACT_PARAM_OR_FAIL_V(body, in_body, false);
	HashMap<ObjectID, BodyState>::ConstIterator E = body_map.find(body->get_instance_id());
	if (!E) {
		return false;
	}
	return E->value.in_tree;
}

void Area2D::set_audio_bus_override(bool in_override) {
	audio_bus_override = in_override;
}

bool Area2D::is_overriding_audio_bus() const {
	return audio_bus_override;
}

void Area2D::set_audio_bus_name(const StringName &in_audio_bus) {
	audio_bus = in_audio_bus;
}

StringName Area2D::get_audio_bus_name() const {
	for (int i = 0; i < AudioSystem::get_singleton()->get_bus_count(); i++) {
		if (AudioSystem::get_singleton()->get_bus_name(i) == audio_bus) {
			return audio_bus;
		}
	}
	return SCENE_NAME(Master);
}

void Area2D::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (in_property.name.begins_with("gravity") && in_property.name != "gravity_space_override") {
		if (gravity_space_override == SPACE_OVERRIDE_DISABLED) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		} else {
			if (gravity_is_point) {
				if (in_property.name == "gravity_direction") {
					in_property.usage = PROPERTY_USAGE_NO_EDITOR;
				}
			} else {
				if (in_property.name.begins_with("gravity_point_")) {
					in_property.usage = PROPERTY_USAGE_NO_EDITOR;
				}
			}
		}
	} else if (in_property.name.begins_with("linear_damp") && in_property.name != "linear_damp_space_override") {
		if (linear_damp_space_override == SPACE_OVERRIDE_DISABLED) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	} else if (in_property.name.begins_with("angular_damp") && in_property.name != "angular_damp_space_override") {
		if (angular_damp_space_override == SPACE_OVERRIDE_DISABLED) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	}
}

void Area2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_gravity_space_override_mode", "space_override_mode"), &Area2D::set_gravity_space_override_mode);
	ClassRegistry::bind_method(D_METHOD("get_gravity_space_override_mode"), &Area2D::get_gravity_space_override_mode);

	ClassRegistry::bind_method(D_METHOD("set_gravity_is_point", "enable"), &Area2D::set_gravity_is_point);
	ClassRegistry::bind_method(D_METHOD("is_gravity_a_point"), &Area2D::is_gravity_a_point);

	ClassRegistry::bind_method(D_METHOD("set_gravity_point_unit_distance", "distance_scale"), &Area2D::set_gravity_point_unit_distance);
	ClassRegistry::bind_method(D_METHOD("get_gravity_point_unit_distance"), &Area2D::get_gravity_point_unit_distance);

	ClassRegistry::bind_method(D_METHOD("set_gravity_point_center", "center"), &Area2D::set_gravity_point_center);
	ClassRegistry::bind_method(D_METHOD("get_gravity_point_center"), &Area2D::get_gravity_point_center);

	ClassRegistry::bind_method(D_METHOD("set_gravity_direction", "direction"), &Area2D::set_gravity_direction);
	ClassRegistry::bind_method(D_METHOD("get_gravity_direction"), &Area2D::get_gravity_direction);

	ClassRegistry::bind_method(D_METHOD("set_gravity", "gravity"), &Area2D::set_gravity);
	ClassRegistry::bind_method(D_METHOD("get_gravity"), &Area2D::get_gravity);

	ClassRegistry::bind_method(D_METHOD("set_linear_damp_space_override_mode", "space_override_mode"), &Area2D::set_linear_damp_space_override_mode);
	ClassRegistry::bind_method(D_METHOD("get_linear_damp_space_override_mode"), &Area2D::get_linear_damp_space_override_mode);

	ClassRegistry::bind_method(D_METHOD("set_angular_damp_space_override_mode", "space_override_mode"), &Area2D::set_angular_damp_space_override_mode);
	ClassRegistry::bind_method(D_METHOD("get_angular_damp_space_override_mode"), &Area2D::get_angular_damp_space_override_mode);

	ClassRegistry::bind_method(D_METHOD("set_linear_damp", "linear_damp"), &Area2D::set_linear_damp);
	ClassRegistry::bind_method(D_METHOD("get_linear_damp"), &Area2D::get_linear_damp);

	ClassRegistry::bind_method(D_METHOD("set_angular_damp", "angular_damp"), &Area2D::set_angular_damp);
	ClassRegistry::bind_method(D_METHOD("get_angular_damp"), &Area2D::get_angular_damp);

	ClassRegistry::bind_method(D_METHOD("set_priority", "priority"), &Area2D::set_priority);
	ClassRegistry::bind_method(D_METHOD("get_priority"), &Area2D::get_priority);

	ClassRegistry::bind_method(D_METHOD("set_monitoring", "enable"), &Area2D::set_monitoring);
	ClassRegistry::bind_method(D_METHOD("is_monitoring"), &Area2D::is_monitoring);

	ClassRegistry::bind_method(D_METHOD("set_monitorable", "enable"), &Area2D::set_monitorable);
	ClassRegistry::bind_method(D_METHOD("is_monitorable"), &Area2D::is_monitorable);

	ClassRegistry::bind_method(D_METHOD("get_overlapping_bodies"), &Area2D::get_overlapping_bodies);
	ClassRegistry::bind_method(D_METHOD("get_overlapping_areas"), &Area2D::get_overlapping_areas);

	ClassRegistry::bind_method(D_METHOD("has_overlapping_bodies"), &Area2D::has_overlapping_bodies);
	ClassRegistry::bind_method(D_METHOD("has_overlapping_areas"), &Area2D::has_overlapping_areas);

	ClassRegistry::bind_method(D_METHOD("overlaps_body", "body"), &Area2D::overlaps_body);
	ClassRegistry::bind_method(D_METHOD("overlaps_area", "area"), &Area2D::overlaps_area);

	ClassRegistry::bind_method(D_METHOD("set_audio_bus_name", "name"), &Area2D::set_audio_bus_name);
	ClassRegistry::bind_method(D_METHOD("get_audio_bus_name"), &Area2D::get_audio_bus_name);

	ClassRegistry::bind_method(D_METHOD("set_audio_bus_override", "enable"), &Area2D::set_audio_bus_override);
	ClassRegistry::bind_method(D_METHOD("is_overriding_audio_bus"), &Area2D::is_overriding_audio_bus);

	ADD_SIGNAL(MethodInfo("body_shape_entered", PropertyInfo(Variant::RID, "body_rid"), PropertyInfo(Variant::OBJECT, "body", PROPERTY_HINT_RESOURCE_TYPE, Entity2D::get_static_class_name()), PropertyInfo(Variant::INT, "body_shape_index"), PropertyInfo(Variant::INT, "local_shape_index")));
	ADD_SIGNAL(MethodInfo("body_shape_exited", PropertyInfo(Variant::RID, "body_rid"), PropertyInfo(Variant::OBJECT, "body", PROPERTY_HINT_RESOURCE_TYPE, Entity2D::get_static_class_name()), PropertyInfo(Variant::INT, "body_shape_index"), PropertyInfo(Variant::INT, "local_shape_index")));
	ADD_SIGNAL(MethodInfo("body_entered", PropertyInfo(Variant::OBJECT, "body", PROPERTY_HINT_RESOURCE_TYPE, Entity2D::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("body_exited", PropertyInfo(Variant::OBJECT, "body", PROPERTY_HINT_RESOURCE_TYPE, Entity2D::get_static_class_name())));

	ADD_SIGNAL(MethodInfo("area_shape_entered", PropertyInfo(Variant::RID, "area_rid"), PropertyInfo(Variant::OBJECT, "area", PROPERTY_HINT_RESOURCE_TYPE, Area2D::get_static_class_name()), PropertyInfo(Variant::INT, "area_shape_index"), PropertyInfo(Variant::INT, "local_shape_index")));
	ADD_SIGNAL(MethodInfo("area_shape_exited", PropertyInfo(Variant::RID, "area_rid"), PropertyInfo(Variant::OBJECT, "area", PROPERTY_HINT_RESOURCE_TYPE, Area2D::get_static_class_name()), PropertyInfo(Variant::INT, "area_shape_index"), PropertyInfo(Variant::INT, "local_shape_index")));
	ADD_SIGNAL(MethodInfo("area_entered", PropertyInfo(Variant::OBJECT, "area", PROPERTY_HINT_RESOURCE_TYPE, Area2D::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("area_exited", PropertyInfo(Variant::OBJECT, "area", PROPERTY_HINT_RESOURCE_TYPE, Area2D::get_static_class_name())));

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "monitoring"), "set_monitoring", "is_monitoring");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "monitorable"), "set_monitorable", "is_monitorable");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "priority", PROPERTY_HINT_RANGE, "0,100000,1,or_greater,or_less"), "set_priority", "get_priority");

	ADD_GROUP("Gravity", "gravity_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "gravity_space_override", PROPERTY_HINT_ENUM, "Disabled,Combine,Combine-Replace,Replace,Replace-Combine", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), "set_gravity_space_override_mode", "get_gravity_space_override_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "gravity_point", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), "set_gravity_is_point", "is_gravity_a_point");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "gravity_point_unit_distance", PROPERTY_HINT_RANGE, "0,1024,0.001,or_greater,exp,suffix:px"), "set_gravity_point_unit_distance", "get_gravity_point_unit_distance");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "gravity_point_center", PROPERTY_HINT_NONE, "suffix:px"), "set_gravity_point_center", "get_gravity_point_center");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "gravity_direction"), "set_gravity_direction", "get_gravity_direction");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "gravity", PROPERTY_HINT_RANGE, U"-4096,4096,0.001,or_less,or_greater,suffix:px/s\u00B2"), "set_gravity", "get_gravity");

	ADD_GROUP("Linear Damp", "linear_damp_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "linear_damp_space_override", PROPERTY_HINT_ENUM, "Disabled,Combine,Combine-Replace,Replace,Replace-Combine", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), "set_linear_damp_space_override_mode", "get_linear_damp_space_override_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "linear_damp", PROPERTY_HINT_RANGE, "0,100,0.001,or_greater"), "set_linear_damp", "get_linear_damp");

	ADD_GROUP("Angular Damp", "angular_damp_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "angular_damp_space_override", PROPERTY_HINT_ENUM, "Disabled,Combine,Combine-Replace,Replace,Replace-Combine", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), "set_angular_damp_space_override_mode", "get_angular_damp_space_override_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "angular_damp", PROPERTY_HINT_RANGE, "0,100,0.001,or_greater"), "set_angular_damp", "get_angular_damp");

	ADD_GROUP("Audio Bus", "audio_bus_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "audio_bus_override"), "set_audio_bus_override", "is_overriding_audio_bus");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "audio_bus_name", PROPERTY_HINT_AUDIO_BUS), "set_audio_bus_name", "get_audio_bus_name");

	BIND_ENUM_VALUE(SPACE_OVERRIDE_DISABLED);
	BIND_ENUM_VALUE(SPACE_OVERRIDE_COMBINE);
	BIND_ENUM_VALUE(SPACE_OVERRIDE_COMBINE_REPLACE);
	BIND_ENUM_VALUE(SPACE_OVERRIDE_REPLACE);
	BIND_ENUM_VALUE(SPACE_OVERRIDE_REPLACE_COMBINE);
}

Area2D::Area2D() :
		CollisionObject2D(PhysicsSystem2D::get_singleton()->area_create(), true) {
	_define_ancestry(AncestralClass::AREA_2D);

	set_gravity(980);
	set_gravity_direction(Vector2(0, 1));
	set_monitoring(true);
	set_monitorable(true);
	set_hide_clip_children(true);
}

Area2D::~Area2D() {
}

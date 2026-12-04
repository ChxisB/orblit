/**************************************************************************/
/*  character_body_spatial.cpp                                            */

#include "character_body_spatial.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"

CharacterBody3D::CharacterBody3D() :
		PhysicsBody3D(PS3DE::BODY_MODE_KINEMATIC) {
}

bool CharacterBody3D::move_and_slide() {
	// Called from _frame or from _step, each with its own delta.
	const double delta = Engine::get_singleton()->is_in_physics_frame() ? get_step_delta() : get_frame_delta();

	for (int i = 0; i < 3; i++) {
		if (locked_axis & (1 << i)) {
			velocity[i] = 0.0;
		}
	}

	previous_position = get_global_transform().origin;
	Vector3 carried_velocity = platform_velocity;
	_refresh_platform_velocity(carried_velocity);

	const bool was_on_floor = collision_state.floor;
	motion_results.clear();
	collision_state = CollisionState();
	last_motion = Vector3();

	if (!carried_velocity.is_zero_approx()) {
		_move_with_platform(carried_velocity * delta);
	}
	if (motion_mode == MOTION_MODE_GROUNDED) {
		_move_and_slide_grounded(delta, was_on_floor);
	} else {
		_move_and_slide_floating(delta);
	}

	real_velocity = get_position_delta() / delta;
	_keep_platform_velocity(carried_velocity);
	return motion_results.size() > 0;
}

// Reads the platform's velocity again, which lags less than the saved one.
void CharacterBody3D::_refresh_platform_velocity(Vector3 &r_velocity) {
	const bool touching = collision_state.floor || collision_state.wall;
	if (!touching || !platform_rid.is_valid()) {
		return;
	}
	const uint32_t layers = collision_state.floor ? platform_floor_layers : platform_wall_layers;
	if ((layers & platform_layer) == 0) {
		r_velocity = Vector3();
		return;
	}

	// A valid RID does not mean the body still exists. Only bodies owned by an
	// Object can be checked, so others can still leave a dangling RID.
	PhysicsDirectBodyState3D *state = nullptr;
	if (platform_object_id.is_null() || ObjectRegistry::get_instance(platform_object_id)) {
		state = PhysicsSystem3D::get_singleton()->body_get_direct_state(platform_rid);
	}
	if (state == nullptr) {
		r_velocity = Vector3();
		platform_rid = RID();
		return;
	}
	r_velocity = state->get_velocity_at_local_position(previous_position - state->get_transform().origin);
}

void CharacterBody3D::_move_with_platform(const Vector3 &in_motion) {
	PS3DT::MotionParameters parameters(get_global_transform(), in_motion, margin);
	parameters.recovery_as_collision = true; // Also report collisions generated only from recovery.
	parameters.exclude_bodies.insert(platform_rid);
	if (platform_object_id.is_valid()) {
		parameters.exclude_objects.insert(platform_object_id);
	}

	PS3DT::MotionResult result;
	if (move_and_collide(parameters, result, false, false)) {
		motion_results.push_back(result);
		CollisionState found;
		_set_collision_direction(result, found);
	}
}

// A body that just left a moving platform keeps its speed.
void CharacterBody3D::_keep_platform_velocity(Vector3 in_platform_velocity) {
	if (platform_on_leave == PLATFORM_ON_LEAVE_DO_NOTHING || collision_state.floor || collision_state.wall) {
		return;
	}
	if (platform_on_leave == PLATFORM_ON_LEAVE_ADD_UPWARD_VELOCITY && in_platform_velocity.dot(up_direction) < 0) {
		in_platform_velocity = in_platform_velocity.slide(up_direction);
	}
	velocity += in_platform_velocity;
}

real_t CharacterBody3D::get_floor_angle(const Vector3 &in_up_direction) const {
	RETURN_VALUE_IF(in_up_direction == Vector3(), 0);
	return Math::acos(floor_normal.dot(in_up_direction));
}

PS3DT::MotionResult CharacterBody3D::get_slide_collision(int in_bounce) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bounce, motion_results.size(), PS3DT::MotionResult());
	return motion_results[in_bounce];
}

Ref<KinematicCollision3D> CharacterBody3D::_get_slide_collision(int in_bounce) {
	RETURN_VALUE_IF_BAD_INDEX(in_bounce, motion_results.size(), Ref<KinematicCollision3D>());
	if (in_bounce >= slide_colliders.size()) {
		slide_colliders.resize(in_bounce + 1);
	}

	Ref<KinematicCollision3D> &cached = slide_colliders.write[in_bounce];
	// A script may still hold the cached one, which must not change under it.
	if (cached.is_null() || cached->get_reference_count() > 1) {
		cached.instantiate();
		cached->owner_id = get_instance_id();
	}
	cached->result = motion_results[in_bounce];
	return cached;
}

Ref<KinematicCollision3D> CharacterBody3D::_get_last_slide_collision() {
	if (motion_results.is_empty()) {
		return Ref<KinematicCollision3D>();
	}
	return _get_slide_collision(motion_results.size() - 1);
}

void CharacterBody3D::set_max_slides(int in_max_slides) {
	RETURN_IF(in_max_slides < 1);
	max_slides = in_max_slides;
}

void CharacterBody3D::set_floor_snap_length(real_t in_floor_snap_length) {
	RETURN_IF(in_floor_snap_length < 0);
	floor_snap_length = in_floor_snap_length;
}

void CharacterBody3D::set_up_direction(const Vector3 &in_up_direction) {
	RETURN_IF_MSG(in_up_direction == Vector3(), "up_direction can't be equal to Vector3.ZERO, consider using Floating motion mode instead.");
	up_direction = in_up_direction.normalized();
}

void CharacterBody3D::_notification(int in_what) {
	if (in_what != NOTIFICATION_ENTER_STAGE) {
		return;
	}
	// Forget what move_and_slide() found before.
	collision_state = CollisionState();
	platform_rid = RID();
	platform_object_id = ObjectID();
	motion_results.clear();
	platform_velocity = Vector3();
	platform_angular_velocity = Vector3();
}

// The order of these calls is the order the members are listed in.
void CharacterBody3D::register_members() {
	_bind_settings();
	_bind_state_queries();
	_add_settings_properties();

	BIND_ENUM_VALUE(MOTION_MODE_GROUNDED);
	BIND_ENUM_VALUE(MOTION_MODE_FLOATING);

	BIND_ENUM_VALUE(PLATFORM_ON_LEAVE_ADD_VELOCITY);
	BIND_ENUM_VALUE(PLATFORM_ON_LEAVE_ADD_UPWARD_VELOCITY);
	BIND_ENUM_VALUE(PLATFORM_ON_LEAVE_DO_NOTHING);
}

void CharacterBody3D::_bind_settings() {
	ClassRegistry::bind_method(D_METHOD("move_and_slide"), &CharacterBody3D::move_and_slide);
	ClassRegistry::bind_method(D_METHOD("apply_floor_snap"), &CharacterBody3D::apply_floor_snap);

	ClassRegistry::bind_method(D_METHOD("set_velocity", "velocity"), &CharacterBody3D::set_velocity);
	ClassRegistry::bind_method(D_METHOD("get_velocity"), &CharacterBody3D::get_velocity);

	ClassRegistry::bind_method(D_METHOD("set_safe_margin", "margin"), &CharacterBody3D::set_safe_margin);
	ClassRegistry::bind_method(D_METHOD("get_safe_margin"), &CharacterBody3D::get_safe_margin);
	ClassRegistry::bind_method(D_METHOD("is_floor_stop_on_slope_enabled"), &CharacterBody3D::is_floor_stop_on_slope_enabled);
	ClassRegistry::bind_method(D_METHOD("set_floor_stop_on_slope_enabled", "enabled"), &CharacterBody3D::set_floor_stop_on_slope_enabled);
	ClassRegistry::bind_method(D_METHOD("set_floor_constant_speed_enabled", "enabled"), &CharacterBody3D::set_floor_constant_speed_enabled);
	ClassRegistry::bind_method(D_METHOD("is_floor_constant_speed_enabled"), &CharacterBody3D::is_floor_constant_speed_enabled);
	ClassRegistry::bind_method(D_METHOD("set_floor_block_on_wall_enabled", "enabled"), &CharacterBody3D::set_floor_block_on_wall_enabled);
	ClassRegistry::bind_method(D_METHOD("is_floor_block_on_wall_enabled"), &CharacterBody3D::is_floor_block_on_wall_enabled);
	ClassRegistry::bind_method(D_METHOD("set_slide_on_ceiling_enabled", "enabled"), &CharacterBody3D::set_slide_on_ceiling_enabled);
	ClassRegistry::bind_method(D_METHOD("is_slide_on_ceiling_enabled"), &CharacterBody3D::is_slide_on_ceiling_enabled);

	ClassRegistry::bind_method(D_METHOD("set_platform_floor_layers", "exclude_layer"), &CharacterBody3D::set_platform_floor_layers);
	ClassRegistry::bind_method(D_METHOD("get_platform_floor_layers"), &CharacterBody3D::get_platform_floor_layers);
	ClassRegistry::bind_method(D_METHOD("set_platform_wall_layers", "exclude_layer"), &CharacterBody3D::set_platform_wall_layers);
	ClassRegistry::bind_method(D_METHOD("get_platform_wall_layers"), &CharacterBody3D::get_platform_wall_layers);

	ClassRegistry::bind_method(D_METHOD("get_max_slides"), &CharacterBody3D::get_max_slides);
	ClassRegistry::bind_method(D_METHOD("set_max_slides", "max_slides"), &CharacterBody3D::set_max_slides);
	ClassRegistry::bind_method(D_METHOD("get_floor_max_angle"), &CharacterBody3D::get_floor_max_angle);
	ClassRegistry::bind_method(D_METHOD("set_floor_max_angle", "radians"), &CharacterBody3D::set_floor_max_angle);
	ClassRegistry::bind_method(D_METHOD("get_floor_snap_length"), &CharacterBody3D::get_floor_snap_length);
	ClassRegistry::bind_method(D_METHOD("set_floor_snap_length", "floor_snap_length"), &CharacterBody3D::set_floor_snap_length);
	ClassRegistry::bind_method(D_METHOD("get_wall_min_slide_angle"), &CharacterBody3D::get_wall_min_slide_angle);
	ClassRegistry::bind_method(D_METHOD("set_wall_min_slide_angle", "radians"), &CharacterBody3D::set_wall_min_slide_angle);
	ClassRegistry::bind_method(D_METHOD("get_up_direction"), &CharacterBody3D::get_up_direction);
	ClassRegistry::bind_method(D_METHOD("set_up_direction", "up_direction"), &CharacterBody3D::set_up_direction);
	ClassRegistry::bind_method(D_METHOD("set_motion_mode", "mode"), &CharacterBody3D::set_motion_mode);
	ClassRegistry::bind_method(D_METHOD("get_motion_mode"), &CharacterBody3D::get_motion_mode);
	ClassRegistry::bind_method(D_METHOD("set_platform_on_leave", "on_leave_apply_velocity"), &CharacterBody3D::set_platform_on_leave);
	ClassRegistry::bind_method(D_METHOD("get_platform_on_leave"), &CharacterBody3D::get_platform_on_leave);
}

void CharacterBody3D::_bind_state_queries() {
	ClassRegistry::bind_method(D_METHOD("is_on_floor"), &CharacterBody3D::is_on_floor);
	ClassRegistry::bind_method(D_METHOD("is_on_floor_only"), &CharacterBody3D::is_on_floor_only);
	ClassRegistry::bind_method(D_METHOD("is_on_ceiling"), &CharacterBody3D::is_on_ceiling);
	ClassRegistry::bind_method(D_METHOD("is_on_ceiling_only"), &CharacterBody3D::is_on_ceiling_only);
	ClassRegistry::bind_method(D_METHOD("is_on_wall"), &CharacterBody3D::is_on_wall);
	ClassRegistry::bind_method(D_METHOD("is_on_wall_only"), &CharacterBody3D::is_on_wall_only);
	ClassRegistry::bind_method(D_METHOD("get_floor_normal"), &CharacterBody3D::get_floor_normal);
	ClassRegistry::bind_method(D_METHOD("get_wall_normal"), &CharacterBody3D::get_wall_normal);
	ClassRegistry::bind_method(D_METHOD("get_last_motion"), &CharacterBody3D::get_last_motion);
	ClassRegistry::bind_method(D_METHOD("get_position_delta"), &CharacterBody3D::get_position_delta);
	ClassRegistry::bind_method(D_METHOD("get_real_velocity"), &CharacterBody3D::get_real_velocity);
	ClassRegistry::bind_method(D_METHOD("get_floor_angle", "up_direction"), &CharacterBody3D::get_floor_angle, DEFVAL(Vector3(0.0, 1.0, 0.0)));
	ClassRegistry::bind_method(D_METHOD("get_platform_velocity"), &CharacterBody3D::get_platform_velocity);
	ClassRegistry::bind_method(D_METHOD("get_platform_angular_velocity"), &CharacterBody3D::get_platform_angular_velocity);
	ClassRegistry::bind_method(D_METHOD("get_slide_collision_count"), &CharacterBody3D::get_slide_collision_count);
	ClassRegistry::bind_method(D_METHOD("get_slide_collision", "slide_idx"), &CharacterBody3D::_get_slide_collision);
	ClassRegistry::bind_method(D_METHOD("get_last_slide_collision"), &CharacterBody3D::_get_last_slide_collision);
}

void CharacterBody3D::_add_settings_properties() {
	ADD_PROPERTY(PropertyInfo(Variant::INT, "motion_mode", PROPERTY_HINT_ENUM, "Grounded,Floating", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), "set_motion_mode", "get_motion_mode");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "up_direction"), "set_up_direction", "get_up_direction");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "slide_on_ceiling"), "set_slide_on_ceiling_enabled", "is_slide_on_ceiling_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "velocity", PROPERTY_HINT_NONE, "suffix:m/s", PROPERTY_USAGE_NO_EDITOR), "set_velocity", "get_velocity");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_slides", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_max_slides", "get_max_slides");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wall_min_slide_angle", PROPERTY_HINT_RANGE, "0,180,0.1,radians_as_degrees", PROPERTY_USAGE_DEFAULT), "set_wall_min_slide_angle", "get_wall_min_slide_angle");

	ADD_GROUP("Floor", "floor_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "floor_stop_on_slope"), "set_floor_stop_on_slope_enabled", "is_floor_stop_on_slope_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "floor_constant_speed"), "set_floor_constant_speed_enabled", "is_floor_constant_speed_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "floor_block_on_wall"), "set_floor_block_on_wall_enabled", "is_floor_block_on_wall_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "floor_max_angle", PROPERTY_HINT_RANGE, "0,180,0.1,radians_as_degrees"), "set_floor_max_angle", "get_floor_max_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "floor_snap_length", PROPERTY_HINT_RANGE, "0,1,0.01,or_greater,suffix:m"), "set_floor_snap_length", "get_floor_snap_length");

	ADD_GROUP("Moving Platform", "platform_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "platform_on_leave", PROPERTY_HINT_ENUM, "Add Velocity,Add Upward Velocity,Do Nothing", PROPERTY_USAGE_DEFAULT), "set_platform_on_leave", "get_platform_on_leave");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "platform_floor_layers", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_platform_floor_layers", "get_platform_floor_layers");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "platform_wall_layers", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_platform_wall_layers", "get_platform_wall_layers");

	ADD_GROUP("Collision", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "safe_margin", PROPERTY_HINT_RANGE, "0.001,256,0.001,suffix:m"), "set_safe_margin", "get_safe_margin");
}

void CharacterBody3D::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint() || motion_mode != MOTION_MODE_FLOATING) {
		return;
	}
	// Floating mode has no floor or ceiling to configure.
	if (in_property.name.begins_with("floor_") || in_property.name == "up_direction" || in_property.name == "slide_on_ceiling") {
		in_property.usage = PROPERTY_USAGE_NO_EDITOR;
	}
}

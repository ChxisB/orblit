/**************************************************************************/
/*  first_person_controller.cpp                                           */

#include "first_person_controller.h"

#include "eye_view.h"
#include "smoothing.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"

FirstPersonController3D::FirstPersonController3D() {
	set_pitch_limit(Math::deg_to_rad(85.0f));
}

void FirstPersonController3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_frame_enabled(true);
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			// No frame comes after this, so the sprint widening comes off now.
			_apply_fov(0.0f);
			set_frame_enabled(false);
		} break;

		case NOTIFICATION_START: {
			_resolve_camera();
			// A body placed with a turn keeps it. The view starts level, so the yaw is the whole delta.
			if (const CharacterBody3D *target = get_body()) {
				look(Vector2(target->get_global_rotation().y, 0.0f));
			}
			shown_view = get_view();
			apply_view();
		} break;

		case NOTIFICATION_FRAME: {
			_on_frame(get_frame_delta());
		} break;
	}
}

void FirstPersonController3D::_resolve_camera() {
	camera.resolve(this, camera_path);
	// Only a camera or a shot is an eye. Anything else is left where it is.
	if (!is_eye(camera.get())) {
		camera.set(nullptr);
	}
}

bool FirstPersonController3D::_has_camera_off_body() const {
	const Entity *eye = get_entity_or_null(camera_path);
	return is_eye(eye) && eye->get_parent() != get_body();
}

Vector3 FirstPersonController3D::get_wish_direction(const ControlInput &in_input) const {
	return get_view().get_flat_direction(in_input.get_move());
}

const ViewAngles &FirstPersonController3D::_get_shown_view() const {
	return look_smoothing > 0.0f ? shown_view : get_view();
}

void FirstPersonController3D::apply_view() {
	CharacterBody3D *target = get_body();
	if (target == nullptr) {
		return;
	}
	const ViewAngles &shown = _get_shown_view();
	target->set_global_rotation(Vector3(0.0f, shown.get_yaw(), 0.0f));
	if (Entity3D *eye = camera.get()) {
		// The camera is a child of the body, so it takes the pitch and the body carries the yaw.
		// The roll turns about the camera's own forward axis, which is where a head tilts.
		const Vector3 shake = CameraTrauma::shake(shake_angle, trauma);
		eye->set_position(Vector3(0.0f, get_eye_height(), 0.0f) + eye_pose.offset);
		eye->set_rotation(Vector3(shown.get_pitch() + shake.x, shake.y, eye_pose.roll + shake.z));
		_apply_fov(eye_pose.fov);
	}
}

void FirstPersonController3D::_apply_fov(float in_degrees) {
	if (Math::is_equal_approx(in_degrees, fov_offset)) {
		return;
	}
	Entity3D *eye = camera.get();
	const float before = get_eye_fov(eye);
	// Only the change is applied, so a game that zooms the camera itself keeps its own value.
	add_eye_fov(eye, in_degrees - fov_offset);
	// A camera holds its view in range, so what it took can be less than what was asked.
	fov_offset = eye == nullptr ? 0.0f : fov_offset + get_eye_fov(eye) - before;
}

void FirstPersonController3D::on_activate() {
	make_eye_current(camera.get());
	shown_view = get_view();
	apply_view();
}

void FirstPersonController3D::after_move(const ControlInput &, float) {
	pending_landing = MAX(pending_landing, get_landing_speed());
}

// The eye state follows the body, so the controller reads the body as the last tick left it.
void FirstPersonController3D::_step_eye(float in_delta_arg) {
	const Vector3 velocity = get_body()->get_velocity();
	const Vector3 right = get_view().get_flat_direction(Vector2(1.0f, 0.0f));
	const float walk_speed = get_walk_speed();
	EyeFrame eye_frame;
	if (walk_speed > 0.0f) {
		eye_frame.speed_ratio = Vector2(velocity.x, velocity.z).length() / walk_speed;
		eye_frame.side_ratio = velocity.dot(right) / walk_speed;
	}
	eye_frame.lean = lean_target;
	eye_frame.sprinting = is_sprinting();
	eye_frame.grounded = get_body()->is_on_floor();
	eye_frame.delta = in_delta_arg;

	if (pending_landing > 0.0f) {
		eye_state = EyeMotion::land(eye_state, pending_landing);
		pending_landing = 0.0f;
	}
	eye_state = EyeMotion::step(eye_settings, eye_state, eye_frame);
	eye_pose = EyeMotion::pose(eye_settings, eye_state);
	if (eye_state.stepped) {
		emit_signal(CACHED_NAME("footstep"), eye_frame.speed_ratio);
	}
}

// The yaw goes the short way round, so a turn across the back of the view does not spin the long way.
void FirstPersonController3D::_ease_view(float in_delta_arg) {
	const ViewAngles &target = get_view();
	const float share = smooth_factor(1.0f / look_smoothing, in_delta_arg);
	const float yaw = shown_view.get_yaw() + Math::angle_difference(shown_view.get_yaw(), target.get_yaw()) * share;
	shown_view = ViewAngles(yaw, Math::lerp(shown_view.get_pitch(), target.get_pitch(), share));
}

void FirstPersonController3D::_on_frame(double in_delta_arg) {
	if (get_body() == nullptr) {
		return;
	}
	if (!is_active()) {
		// A switch does not tell this controller, so the sprint widening comes off here.
		_apply_fov(0.0f);
		return;
	}
	const float delta = float(in_delta_arg);
	_step_eye(delta);
	trauma = CameraTrauma::step(trauma, delta);
	if (look_smoothing > 0.0f) {
		_ease_view(delta);
	}
	apply_view();
}

void FirstPersonController3D::set_look_smoothing(float in_seconds) {
	look_smoothing = MAX(in_seconds, 0.0f);
	shown_view = get_view();
}

void FirstPersonController3D::set_camera(const EntityPath &in_path) {
	camera_path = in_path;
	if (is_ready()) {
		_apply_fov(0.0f);
		_resolve_camera();
		apply_view();
	}
	update_configuration_warnings();
}

PackedStringArray FirstPersonController3D::get_configuration_warnings() const {
	PackedStringArray warnings = BodyController3D::get_configuration_warnings();
	if (_has_camera_off_body()) {
		warnings.push_back(RTR("The camera must be a direct child of the body. It takes the pitch and the body takes the yaw."));
	}
	return warnings;
}

void FirstPersonController3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_camera", "path"), &FirstPersonController3D::set_camera);
	ClassRegistry::bind_method(D_METHOD("get_camera"), &FirstPersonController3D::get_camera);

	ClassRegistry::bind_method(D_METHOD("add_trauma", "amount"), &FirstPersonController3D::add_trauma);
	ClassRegistry::bind_method(D_METHOD("set_lean", "lean"), &FirstPersonController3D::set_lean);
	ClassRegistry::bind_method(D_METHOD("get_lean"), &FirstPersonController3D::get_lean);

	ClassRegistry::bind_method(D_METHOD("set_bob_amount", "meters"), &FirstPersonController3D::set_bob_amount);
	ClassRegistry::bind_method(D_METHOD("get_bob_amount"), &FirstPersonController3D::get_bob_amount);
	ClassRegistry::bind_method(D_METHOD("set_bob_step_rate", "rate"), &FirstPersonController3D::set_bob_step_rate);
	ClassRegistry::bind_method(D_METHOD("get_bob_step_rate"), &FirstPersonController3D::get_bob_step_rate);
	ClassRegistry::bind_method(D_METHOD("set_landing_dip", "meters"), &FirstPersonController3D::set_landing_dip);
	ClassRegistry::bind_method(D_METHOD("get_landing_dip"), &FirstPersonController3D::get_landing_dip);
	ClassRegistry::bind_method(D_METHOD("set_tilt_angle", "radians"), &FirstPersonController3D::set_tilt_angle);
	ClassRegistry::bind_method(D_METHOD("get_tilt_angle"), &FirstPersonController3D::get_tilt_angle);
	ClassRegistry::bind_method(D_METHOD("set_lean_angle", "radians"), &FirstPersonController3D::set_lean_angle);
	ClassRegistry::bind_method(D_METHOD("get_lean_angle"), &FirstPersonController3D::get_lean_angle);
	ClassRegistry::bind_method(D_METHOD("set_lean_distance", "meters"), &FirstPersonController3D::set_lean_distance);
	ClassRegistry::bind_method(D_METHOD("get_lean_distance"), &FirstPersonController3D::get_lean_distance);
	ClassRegistry::bind_method(D_METHOD("set_sprint_fov", "degrees"), &FirstPersonController3D::set_sprint_fov);
	ClassRegistry::bind_method(D_METHOD("get_sprint_fov"), &FirstPersonController3D::get_sprint_fov);
	ClassRegistry::bind_method(D_METHOD("set_shake_angle", "radians"), &FirstPersonController3D::set_shake_angle);
	ClassRegistry::bind_method(D_METHOD("get_shake_angle"), &FirstPersonController3D::get_shake_angle);
	ClassRegistry::bind_method(D_METHOD("set_look_smoothing", "seconds"), &FirstPersonController3D::set_look_smoothing);
	ClassRegistry::bind_method(D_METHOD("get_look_smoothing"), &FirstPersonController3D::get_look_smoothing);

	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "camera", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Camera3D,VirtualCamera3D"), "set_camera", "get_camera");

	ADD_GROUP("Head Motion", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "bob_amount", PROPERTY_HINT_RANGE, "0,0.2,0.001,or_greater,suffix:m"), "set_bob_amount", "get_bob_amount");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "bob_step_rate", PROPERTY_HINT_RANGE, "0,6,0.01,or_greater,suffix:steps/s"), "set_bob_step_rate", "get_bob_step_rate");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "landing_dip", PROPERTY_HINT_RANGE, "0,0.6,0.001,or_greater,suffix:m"), "set_landing_dip", "get_landing_dip");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "tilt_angle", PROPERTY_HINT_RANGE, "0,15,0.1,radians_as_degrees"), "set_tilt_angle", "get_tilt_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lean_angle", PROPERTY_HINT_RANGE, "0,45,0.1,radians_as_degrees"), "set_lean_angle", "get_lean_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lean_distance", PROPERTY_HINT_RANGE, "0,1,0.01,or_greater,suffix:m"), "set_lean_distance", "get_lean_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sprint_fov", PROPERTY_HINT_RANGE, "0,40,0.1,suffix:degrees"), "set_sprint_fov", "get_sprint_fov");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "shake_angle", PROPERTY_HINT_RANGE, "0,30,0.1,radians_as_degrees"), "set_shake_angle", "get_shake_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "look_smoothing", PROPERTY_HINT_RANGE, "0,0.5,0.01,or_greater,suffix:s"), "set_look_smoothing", "get_look_smoothing");

	ADD_SIGNAL(MethodInfo("footstep", PropertyInfo(Variant::FLOAT, "speed_ratio")));

	const EyeSettings eye_defaults;
	ADD_PROPERTY_DEFAULT("bob_amount", eye_defaults.bob_amount);
	ADD_PROPERTY_DEFAULT("bob_step_rate", eye_defaults.step_rate);
	ADD_PROPERTY_DEFAULT("landing_dip", eye_defaults.landing_dip);
	ADD_PROPERTY_DEFAULT("tilt_angle", eye_defaults.tilt_angle);
	ADD_PROPERTY_DEFAULT("lean_angle", eye_defaults.lean_angle);
	ADD_PROPERTY_DEFAULT("lean_distance", eye_defaults.lean_distance);
	ADD_PROPERTY_DEFAULT("sprint_fov", eye_defaults.sprint_fov);
	ADD_PROPERTY_DEFAULT("shake_angle", 0.0f);
	ADD_PROPERTY_DEFAULT("look_smoothing", 0.0f);
}

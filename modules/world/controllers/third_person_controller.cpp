/**************************************************************************/
/*  third_person_controller.cpp                                           */

#include "third_person_controller.h"

#include "eye_view.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"

namespace {
// Below this horizontal speed the body counts as still and keeps its facing.
constexpr float MOVING_SPEED = 0.1f;
} // namespace

ThirdPersonController3D::ThirdPersonController3D() {
	// Looking up swings the camera under the character, so the default stops short of a pole.
	set_pitch_limit(Math::deg_to_rad(70.0f));
}

void ThirdPersonController3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_frame_enabled(true);
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			set_frame_enabled(false);
		} break;

		case NOTIFICATION_START: {
			_resolve_boom();
			// A body placed with a turn starts with the camera behind it. The view starts level, so the yaw is the whole delta.
			if (const CharacterBody3D *target = get_body()) {
				look(Vector2(target->get_global_rotation().y, 0.0f));
			}
			apply_view();
		} break;

		case NOTIFICATION_FRAME: {
			CameraBoom3D *arm = boom.get();
			if (arm != nullptr && is_active()) {
				arm->follow(float(get_frame_delta()));
			}
		} break;
	}
}

void ThirdPersonController3D::_resolve_boom() {
	boom.resolve(this, boom_path);
}

// A tank body moves along its own facing, so only the forward and back part of the stick counts.
Vector3 ThirdPersonController3D::get_wish_direction(const ControlInput &in_input) const {
	if (control_style == STYLE_TANK) {
		return Basis(Vector3(0.0f, 1.0f, 0.0f), get_body()->get_global_rotation().y).xform(Vector3(0.0f, 0.0f, in_input.get_move().y));
	}
	return get_view().get_flat_direction(in_input.get_move());
}

// The boom is a child of the body, so it follows the body. The controller sets its height and its turn.
void ThirdPersonController3D::apply_view() {
	if (CameraBoom3D *arm = boom.get()) {
		arm->set_position(Vector3(arm->get_position().x, get_eye_height(), arm->get_position().z));
		arm->set_global_basis(get_view().get_basis());
	}
}

void ThirdPersonController3D::on_activate() {
	if (const CameraBoom3D *arm = boom.get()) {
		make_eye_current(arm->get_held());
	}
	apply_view();
}

void ThirdPersonController3D::after_move(const ControlInput &in_input, float in_delta_arg) {
	if (control_style == STYLE_TANK) {
		_turn_with_input(in_input.get_move().x, in_delta_arg);
	} else {
		_turn_toward_travel(in_delta_arg);
	}
}

// Left on the stick turns the body left, and the view turns with it so the camera stays behind.
void ThirdPersonController3D::_turn_with_input(float in_side, float in_delta_arg) {
	const float turn = -in_side * tank_turn_speed * in_delta_arg;
	if (turn == 0.0f) {
		return;
	}
	CharacterBody3D *target = get_body();
	target->set_global_rotation(Vector3(0.0f, target->get_global_rotation().y + turn, 0.0f));
	look(Vector2(turn, 0.0f));
}

void ThirdPersonController3D::_turn_toward_travel(float in_delta_arg) {
	CharacterBody3D *target = get_body();
	const Vector2 flat(target->get_velocity().x, target->get_velocity().z);
	if (flat.length_squared() < MOVING_SPEED * MOVING_SPEED) {
		return;
	}
	const float yaw = target->get_global_rotation().y;
	const float goal = face_camera ? get_view().get_yaw() : Math::atan2(-flat.x, -flat.y);
	const float step = turn_speed * in_delta_arg;
	target->set_global_rotation(Vector3(0.0f, yaw + CLAMP(Math::angle_difference(yaw, goal), -step, step), 0.0f));
}

void ThirdPersonController3D::set_boom(const EntityPath &in_path) {
	boom_path = in_path;
	if (is_ready()) {
		_resolve_boom();
		apply_view();
	}
	update_configuration_warnings();
}

PackedStringArray ThirdPersonController3D::get_configuration_warnings() const {
	PackedStringArray warnings = BodyController3D::get_configuration_warnings();
	if (boom_path.is_empty() || Object::cast_to<CameraBoom3D>(get_entity_or_null(boom_path)) == nullptr) {
		warnings.push_back(RTR("Set the boom to a CameraBoom3D below the body. Without one the camera does not follow."));
	}
	return warnings;
}

void ThirdPersonController3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_boom", "path"), &ThirdPersonController3D::set_boom);
	ClassRegistry::bind_method(D_METHOD("get_boom"), &ThirdPersonController3D::get_boom);
	ClassRegistry::bind_method(D_METHOD("set_control_style", "style"), &ThirdPersonController3D::set_control_style);
	ClassRegistry::bind_method(D_METHOD("get_control_style"), &ThirdPersonController3D::get_control_style);
	ClassRegistry::bind_method(D_METHOD("set_tank_turn_speed", "speed"), &ThirdPersonController3D::set_tank_turn_speed);
	ClassRegistry::bind_method(D_METHOD("get_tank_turn_speed"), &ThirdPersonController3D::get_tank_turn_speed);
	ClassRegistry::bind_method(D_METHOD("set_turn_speed", "speed"), &ThirdPersonController3D::set_turn_speed);
	ClassRegistry::bind_method(D_METHOD("get_turn_speed"), &ThirdPersonController3D::get_turn_speed);
	ClassRegistry::bind_method(D_METHOD("set_face_camera", "face"), &ThirdPersonController3D::set_face_camera);
	ClassRegistry::bind_method(D_METHOD("is_face_camera"), &ThirdPersonController3D::is_face_camera);

	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "boom", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "CameraBoom3D"), "set_boom", "get_boom");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "control_style", PROPERTY_HINT_ENUM, "Camera Relative,Tank"), "set_control_style", "get_control_style");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "turn_speed", PROPERTY_HINT_RANGE, "0,50,0.1,or_greater,radians_as_degrees"), "set_turn_speed", "get_turn_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "tank_turn_speed", PROPERTY_HINT_RANGE, "0,10,0.1,or_greater,radians_as_degrees"), "set_tank_turn_speed", "get_tank_turn_speed");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "face_camera"), "set_face_camera", "is_face_camera");

	BIND_ENUM_VALUE(STYLE_CAMERA_RELATIVE);
	BIND_ENUM_VALUE(STYLE_TANK);
}

/**************************************************************************/
/*  first_person_controller.cpp                                           */

#include "first_person_controller.h"

#include "core/object/class_registry.h"

FirstPersonController3D::FirstPersonController3D() {
	set_pitch_limit(Math::deg_to_rad(85.0f));
}

void FirstPersonController3D::_notification(int p_what) {
	if (p_what != NOTIFICATION_START) {
		return;
	}
	_resolve_camera();
	// A body placed with a turn keeps it. The view starts level, so the yaw is the whole delta.
	if (const CharacterBody3D *target = get_body()) {
		look(Vector2(target->get_global_rotation().y, 0.0f));
	}
	apply_view();
}

void FirstPersonController3D::_resolve_camera() {
	camera.resolve(this, camera_path);
}

bool FirstPersonController3D::_has_camera_off_body() const {
	const Camera3D *eye = Object::cast_to<Camera3D>(get_entity_or_null(camera_path));
	return eye != nullptr && eye->get_parent() != get_body();
}

Vector3 FirstPersonController3D::get_wish_direction(const ControlInput &p_input) const {
	return get_view().get_flat_direction(p_input.get_move());
}

void FirstPersonController3D::apply_view() {
	CharacterBody3D *target = get_body();
	if (target == nullptr) {
		return;
	}
	target->set_global_rotation(Vector3(0.0f, get_view().get_yaw(), 0.0f));
	if (Camera3D *eye = camera.get()) {
		// The camera is a child of the body, so it takes the pitch and the body carries the yaw.
		eye->set_position(Vector3(0.0f, eye_height, 0.0f));
		eye->set_rotation(Vector3(get_view().get_pitch(), 0.0f, 0.0f));
	}
}

void FirstPersonController3D::on_activate() {
	if (Camera3D *eye = camera.get()) {
		eye->make_current();
	}
	apply_view();
}

void FirstPersonController3D::set_camera(const EntityPath &p_path) {
	camera_path = p_path;
	if (is_ready()) {
		_resolve_camera();
		apply_view();
	}
	update_configuration_warnings();
}

void FirstPersonController3D::set_eye_height(float p_height) {
	eye_height = MAX(p_height, 0.0f);
	apply_view();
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
	ClassRegistry::bind_method(D_METHOD("set_eye_height", "height"), &FirstPersonController3D::set_eye_height);
	ClassRegistry::bind_method(D_METHOD("get_eye_height"), &FirstPersonController3D::get_eye_height);

	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "camera", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Camera3D"), "set_camera", "get_camera");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "eye_height", PROPERTY_HINT_RANGE, "0,3,0.01,or_greater,suffix:m"), "set_eye_height", "get_eye_height");
}

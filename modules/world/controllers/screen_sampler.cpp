/**************************************************************************/
/*  screen_sampler.cpp                                                    */

#include "screen_sampler.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"

ScreenSampler::ScreenSampler() {
	// The controller steps at priority zero. A lower value runs first, so it reads this tick's input.
	set_run_physics_priority(-1);
}

void ScreenSampler::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_step_enabled(true);
				set_frame_enabled(true);
			}
		} break;

		case NOTIFICATION_START: {
			_resolve();
		} break;

		case NOTIFICATION_STEP: {
			_push_input();
		} break;

		case NOTIFICATION_FRAME: {
			_push_look();
		} break;
	}
}

void ScreenSampler::_resolve() {
	controller.resolve(this, controller_path);
	move_stick.resolve(this, move_stick_path);
	look_stick.resolve(this, look_stick_path);
	jump_button.resolve(this, jump_button_path);
	sprint_button.resolve(this, sprint_button_path);
	crouch_button.resolve(this, crouch_button_path);
}

void ScreenSampler::_set_path(EntityPath &out_field, const EntityPath &in_path) {
	out_field = in_path;
	if (is_ready()) {
		_resolve();
	}
}

bool ScreenSampler::_is_held(const EntityRef<BaseButton> &in_button) {
	const BaseButton *button = in_button.get();
	return button != nullptr && button->is_pressed();
}

void ScreenSampler::_push_input() {
	BodyController3D *target = controller.get();
	if (target == nullptr) {
		return;
	}
	const VirtualJoystick *stick = move_stick.get();
	const Vector2 move = stick == nullptr ? Vector2() : stick->get_value();
	const bool jump = _is_held(jump_button);
	// A full push on the move stick sprints, so a phone needs no sprint button.
	const bool sprint = _is_held(sprint_button) || (sprint_past_threshold && stick != nullptr && stick->is_past_threshold());
	const bool crouch = _is_held(crouch_button);
	const bool driving = move != Vector2() || jump || sprint || crouch;
	// An idle pad stays silent so it cannot wipe the move of a device sampler. One last push says it stopped.
	if (driving || was_driving) {
		target->set_input(move, jump, sprint, crouch);
	}
	was_driving = driving;
}

void ScreenSampler::_push_look() {
	BodyController3D *target = controller.get();
	const VirtualJoystick *stick = look_stick.get();
	if (target != nullptr && stick != nullptr) {
		// Stick right turns right and stick down looks down, as with the mouse.
		target->look(-stick->get_value() * look_speed * float(get_frame_delta()));
	}
}

PackedStringArray ScreenSampler::get_configuration_warnings() const {
	PackedStringArray warnings = Entity::get_configuration_warnings();
	if (Object::cast_to<BodyController3D>(get_entity_or_null(controller_path)) == nullptr) {
		warnings.push_back(RTR("Set Controller to a BodyController3D."));
	}
	return warnings;
}

void ScreenSampler::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_controller", "path"), &ScreenSampler::set_controller);
	ClassRegistry::bind_method(D_METHOD("get_controller"), &ScreenSampler::get_controller);
	ClassRegistry::bind_method(D_METHOD("set_move_stick", "path"), &ScreenSampler::set_move_stick);
	ClassRegistry::bind_method(D_METHOD("get_move_stick"), &ScreenSampler::get_move_stick);
	ClassRegistry::bind_method(D_METHOD("set_look_stick", "path"), &ScreenSampler::set_look_stick);
	ClassRegistry::bind_method(D_METHOD("get_look_stick"), &ScreenSampler::get_look_stick);
	ClassRegistry::bind_method(D_METHOD("set_jump_button", "path"), &ScreenSampler::set_jump_button);
	ClassRegistry::bind_method(D_METHOD("get_jump_button"), &ScreenSampler::get_jump_button);
	ClassRegistry::bind_method(D_METHOD("set_sprint_button", "path"), &ScreenSampler::set_sprint_button);
	ClassRegistry::bind_method(D_METHOD("get_sprint_button"), &ScreenSampler::get_sprint_button);
	ClassRegistry::bind_method(D_METHOD("set_crouch_button", "path"), &ScreenSampler::set_crouch_button);
	ClassRegistry::bind_method(D_METHOD("get_crouch_button"), &ScreenSampler::get_crouch_button);
	ClassRegistry::bind_method(D_METHOD("set_look_speed", "speed"), &ScreenSampler::set_look_speed);
	ClassRegistry::bind_method(D_METHOD("get_look_speed"), &ScreenSampler::get_look_speed);
	ClassRegistry::bind_method(D_METHOD("set_sprint_past_threshold", "sprint"), &ScreenSampler::set_sprint_past_threshold);
	ClassRegistry::bind_method(D_METHOD("is_sprint_past_threshold"), &ScreenSampler::is_sprint_past_threshold);

	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "controller", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "BodyController3D"), "set_controller", "get_controller");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "move_stick", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "VirtualJoystick"), "set_move_stick", "get_move_stick");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "look_stick", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "VirtualJoystick"), "set_look_stick", "get_look_stick");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "jump_button", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "BaseButton"), "set_jump_button", "get_jump_button");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "sprint_button", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "BaseButton"), "set_sprint_button", "get_sprint_button");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "crouch_button", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "BaseButton"), "set_crouch_button", "get_crouch_button");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "look_speed", PROPERTY_HINT_RANGE, "0,20,0.01,or_greater,suffix:rad/s"), "set_look_speed", "get_look_speed");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "sprint_past_threshold"), "set_sprint_past_threshold", "is_sprint_past_threshold");
}

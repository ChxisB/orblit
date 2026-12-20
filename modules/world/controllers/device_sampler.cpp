/**************************************************************************/
/*  device_sampler.cpp                                                    */

#include "device_sampler.h"

#include "first_person_controller.h"

#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/object/class_registry.h"

// A resting stick still reads a little. Below this the stick counts as centered.
static constexpr float STICK_DEADZONE = 0.2f;

DeviceSampler::DeviceSampler() {
	// The controller steps at priority zero. A lower value runs first, so it reads this tick's input.
	set_run_physics_priority(-1);
}

void DeviceSampler::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_step_enabled(true);
				set_frame_enabled(true);
				set_input_enabled(true);
			}
		} break;

		case NOTIFICATION_START: {
			_resolve();
			if (capture_mouse && !Engine::get_singleton()->is_editor_hint()) {
				Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_CAPTURED);
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			if (capture_mouse && !Engine::get_singleton()->is_editor_hint()) {
				Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_VISIBLE);
			}
		} break;

		case NOTIFICATION_STEP: {
			_push_input();
		} break;

		case NOTIFICATION_FRAME: {
			// shortcut: reads the first gamepad only, so a second pad cannot look. Upgrade for local multiplayer.
			const Input *device_input = Input::get_singleton();
			const Vector2 stick(device_input->get_joy_axis(0, JoyAxis::RIGHT_X), device_input->get_joy_axis(0, JoyAxis::RIGHT_Y));
			BodyController3D *target = controller.get();
			if (target != nullptr) {
				target->look(get_stick_look(stick, get_frame_delta()));
			}
		} break;
	}
}

// Escape frees the pointer and a click takes it back.
void DeviceSampler::_follow_capture(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> button = in_event;
	if (in_event->is_action_pressed("ui_cancel")) {
		Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_VISIBLE);
	} else if (button.is_valid() && button->is_pressed()) {
		Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_CAPTURED);
	}
}

void DeviceSampler::input(const Ref<InputEvent> &in_event) {
	if (capture_mouse) {
		_follow_capture(in_event);
	}
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid() && Input::get_singleton()->get_mouse_mode() == Input::MouseMode::MOUSE_MODE_CAPTURED) {
		turn(motion->get_relative());
	}
}

bool DeviceSampler::_has_all_actions() const {
	const InputMap *map = InputMap::get_singleton();
	for (const StringName &action : { action_left, action_right, action_forward, action_back, action_jump, action_sprint }) {
		if (!map->has_action(action)) {
			return false;
		}
	}
	return true;
}

bool DeviceSampler::_is_optional_held(const StringName &in_action_arg) {
	// Reading a missing action prints an error, and an optional one may be missing.
	return InputMap::get_singleton()->has_action(in_action_arg) && Input::get_singleton()->is_action_pressed(in_action_arg);
}

void DeviceSampler::_resolve() {
	controller.resolve(this, controller_path);
	actions_ready = _has_all_actions();
	if (!actions_ready) {
		PRINT_WARNING("DeviceSampler reads no input until every action name exists in the input map.");
	}
}

void DeviceSampler::_push_input() {
	BodyController3D *target = controller.get();
	if (target == nullptr) {
		return;
	}
	if (!actions_ready) {
		// A game may add its actions after this node starts, for example from an autoload.
		actions_ready = _has_all_actions();
	}
	if (!actions_ready) {
		return;
	}
	const Input *device_input = Input::get_singleton();
	const Vector2 move = device_input->get_vector(action_left, action_right, action_forward, action_back);
	const bool jump = device_input->is_action_pressed(action_jump);
	const bool sprint = device_input->is_action_pressed(action_sprint);
	const bool crouch = _is_optional_held(action_crouch);
	const bool driving = move != Vector2() || jump || sprint || crouch;
	// An idle keyboard stays silent so it cannot wipe the move of a screen sampler. One last push says it stopped.
	if (driving || was_driving) {
		target->set_input(move, jump, sprint, crouch);
	}
	was_driving = driving;
	_push_lean();
}

// Left and right together cancel. An idle pair stays silent, so it cannot wipe a lean set by the game. One last push says it stopped.
void DeviceSampler::_push_lean() {
	FirstPersonController3D *head = Object::cast_to<FirstPersonController3D>(controller.get());
	if (head == nullptr) {
		return;
	}
	const float lean = (_is_optional_held(action_lean_right) ? 1.0f : 0.0f) - (_is_optional_held(action_lean_left) ? 1.0f : 0.0f);
	const bool leaning = lean != 0.0f;
	if (leaning || was_leaning) {
		head->set_lean(lean);
	}
	was_leaning = leaning;
}

void DeviceSampler::turn(const Vector2 &in_relative) {
	BodyController3D *target = controller.get();
	if (target != nullptr) {
		target->look(-in_relative * sensitivity);
	}
}

Vector2 DeviceSampler::get_stick_look(const Vector2 &in_stick, double in_delta_arg) const {
	if (in_stick.length() < STICK_DEADZONE) {
		return Vector2();
	}
	return -in_stick * stick_look_speed * float(in_delta_arg);
}

void DeviceSampler::set_controller(const EntityPath &in_path) {
	controller_path = in_path;
	if (is_ready()) {
		_resolve();
	}
}

PackedStringArray DeviceSampler::get_configuration_warnings() const {
	PackedStringArray warnings = Entity::get_configuration_warnings();
	if (!_has_all_actions()) {
		warnings.push_back(RTR("Every action name must exist in the input map. Add the move, jump and sprint actions, or set other names."));
	}
	if (Object::cast_to<BodyController3D>(get_entity_or_null(controller_path)) == nullptr) {
		warnings.push_back(RTR("Set Controller to a BodyController3D."));
	}
	return warnings;
}

void DeviceSampler::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_controller", "path"), &DeviceSampler::set_controller);
	ClassRegistry::bind_method(D_METHOD("get_controller"), &DeviceSampler::get_controller);
	ClassRegistry::bind_method(D_METHOD("set_action_left", "action"), &DeviceSampler::set_action_left);
	ClassRegistry::bind_method(D_METHOD("get_action_left"), &DeviceSampler::get_action_left);
	ClassRegistry::bind_method(D_METHOD("set_action_right", "action"), &DeviceSampler::set_action_right);
	ClassRegistry::bind_method(D_METHOD("get_action_right"), &DeviceSampler::get_action_right);
	ClassRegistry::bind_method(D_METHOD("set_action_forward", "action"), &DeviceSampler::set_action_forward);
	ClassRegistry::bind_method(D_METHOD("get_action_forward"), &DeviceSampler::get_action_forward);
	ClassRegistry::bind_method(D_METHOD("set_action_back", "action"), &DeviceSampler::set_action_back);
	ClassRegistry::bind_method(D_METHOD("get_action_back"), &DeviceSampler::get_action_back);
	ClassRegistry::bind_method(D_METHOD("set_action_jump", "action"), &DeviceSampler::set_action_jump);
	ClassRegistry::bind_method(D_METHOD("get_action_jump"), &DeviceSampler::get_action_jump);
	ClassRegistry::bind_method(D_METHOD("set_action_sprint", "action"), &DeviceSampler::set_action_sprint);
	ClassRegistry::bind_method(D_METHOD("get_action_sprint"), &DeviceSampler::get_action_sprint);
	ClassRegistry::bind_method(D_METHOD("set_action_crouch", "action"), &DeviceSampler::set_action_crouch);
	ClassRegistry::bind_method(D_METHOD("get_action_crouch"), &DeviceSampler::get_action_crouch);
	ClassRegistry::bind_method(D_METHOD("set_action_lean_left", "action"), &DeviceSampler::set_action_lean_left);
	ClassRegistry::bind_method(D_METHOD("get_action_lean_left"), &DeviceSampler::get_action_lean_left);
	ClassRegistry::bind_method(D_METHOD("set_action_lean_right", "action"), &DeviceSampler::set_action_lean_right);
	ClassRegistry::bind_method(D_METHOD("get_action_lean_right"), &DeviceSampler::get_action_lean_right);
	ClassRegistry::bind_method(D_METHOD("set_sensitivity", "sensitivity"), &DeviceSampler::set_sensitivity);
	ClassRegistry::bind_method(D_METHOD("get_sensitivity"), &DeviceSampler::get_sensitivity);
	ClassRegistry::bind_method(D_METHOD("set_stick_look_speed", "speed"), &DeviceSampler::set_stick_look_speed);
	ClassRegistry::bind_method(D_METHOD("get_stick_look_speed"), &DeviceSampler::get_stick_look_speed);
	ClassRegistry::bind_method(D_METHOD("set_capture_mouse", "capture"), &DeviceSampler::set_capture_mouse);
	ClassRegistry::bind_method(D_METHOD("is_capturing_mouse"), &DeviceSampler::is_capturing_mouse);

	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "controller", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "BodyController3D"), "set_controller", "get_controller");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_left"), "set_action_left", "get_action_left");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_right"), "set_action_right", "get_action_right");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_forward"), "set_action_forward", "get_action_forward");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_back"), "set_action_back", "get_action_back");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_jump"), "set_action_jump", "get_action_jump");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_sprint"), "set_action_sprint", "get_action_sprint");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_crouch"), "set_action_crouch", "get_action_crouch");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_lean_left"), "set_action_lean_left", "get_action_lean_left");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_lean_right"), "set_action_lean_right", "get_action_lean_right");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sensitivity", PROPERTY_HINT_RANGE, "0,0.1,0.0001,or_greater,suffix:rad/px"), "set_sensitivity", "get_sensitivity");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "stick_look_speed", PROPERTY_HINT_RANGE, "0,20,0.01,or_greater,suffix:rad/s"), "set_stick_look_speed", "get_stick_look_speed");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "capture_mouse"), "set_capture_mouse", "is_capturing_mouse");
}

/**************************************************************************/
/*  body_controller.cpp                                                   */

#include "body_controller.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"

void BodyController3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_STAGE: {
			body = _find_body();
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_step_enabled(true);
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			body = nullptr;
			set_step_enabled(false);
		} break;

		case NOTIFICATION_PARENTED: {
			update_configuration_warnings();
		} break;

		case NOTIFICATION_STEP: {
			tick(get_step_delta());
		} break;
	}
}

CharacterBody3D *BodyController3D::_find_body() const {
	for (Entity *ancestor = get_parent(); ancestor != nullptr; ancestor = ancestor->get_parent()) {
		if (CharacterBody3D *found = Object::cast_to<CharacterBody3D>(ancestor)) {
			return found;
		}
	}
	return nullptr;
}

ControlInput BodyController3D::_build_input() const {
	if (frozen) {
		return ControlInput();
	}
	return ControlInput(move, uint8_t(pushed_buttons | latched_presses), last_tick_buttons);
}

void BodyController3D::_consume_input() {
	last_tick_buttons = uint8_t(pushed_buttons | latched_presses);
	latched_presses = 0;
}

void BodyController3D::tick(double p_delta) {
	if (!active || body == nullptr) {
		return;
	}
	const ControlInput input = _build_input();
	_consume_input();

	const MotorFrame frame{ input, get_wish_direction(input), body->is_on_floor(), float(p_delta) };
	motor_state = MovementMotor::step(settings, motor_state, frame);
	body->set_velocity(motor_state.velocity);
	body->move_and_slide();
	motor_state.velocity = body->get_velocity();
	after_move(float(p_delta));
}

void BodyController3D::set_input(const Vector2 &p_move, bool p_jump, bool p_sprint) {
	// A sampler may feed every controller under a switch. Only the active one listens.
	if (!active) {
		return;
	}
	move = p_move;
	const uint8_t held = uint8_t((p_jump ? ControlInput::BUTTON_JUMP : 0) | (p_sprint ? ControlInput::BUTTON_SPRINT : 0));
	latched_presses |= uint8_t(held & ~pushed_buttons);
	pushed_buttons = held;
}

void BodyController3D::look(const Vector2 &p_delta) {
	// A resting stick calls this every frame, so a zero turn must cost nothing.
	// An inactive controller must not turn the shared body or boom.
	if (!active || p_delta == Vector2()) {
		return;
	}
	view = view.rotated(p_delta, pitch_limit);
	apply_view();
}

void BodyController3D::activate() {
	active = true;
	motor_state = MotorState();
	// A sampler that has gone quiet never reports a release, so old intent must not carry over.
	move = Vector2();
	pushed_buttons = 0;
	latched_presses = 0;
	last_tick_buttons = 0;
	on_activate();
}

void BodyController3D::deactivate() {
	active = false;
}

ControllerState BodyController3D::capture_state() const {
	return { body == nullptr ? Vector3() : body->get_global_position(), motor_state.velocity, view };
}

void BodyController3D::adopt_state(const ControllerState &p_state) {
	if (body != nullptr) {
		body->set_global_position(p_state.position);
	}
	motor_state.velocity = p_state.velocity;
	// This controller may allow less pitch than the one the state came from.
	view = p_state.view.rotated(Vector2(), pitch_limit);
	apply_view();
}

PackedStringArray BodyController3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity::get_configuration_warnings();
	if (_find_body() == nullptr) {
		warnings.push_back(RTR("A controller drives the CharacterBody3D above it. Add it as a descendant of one."));
	}
	return warnings;
}

void BodyController3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_input", "move", "jump", "sprint"), &BodyController3D::set_input);
	ClassRegistry::bind_method(D_METHOD("look", "delta"), &BodyController3D::look);
	ClassRegistry::bind_method(D_METHOD("is_active"), &BodyController3D::is_active);

	ClassRegistry::bind_method(D_METHOD("set_frozen", "frozen"), &BodyController3D::set_frozen);
	ClassRegistry::bind_method(D_METHOD("is_frozen"), &BodyController3D::is_frozen);
	ClassRegistry::bind_method(D_METHOD("set_pitch_limit", "limit"), &BodyController3D::set_pitch_limit);
	ClassRegistry::bind_method(D_METHOD("get_pitch_limit"), &BodyController3D::get_pitch_limit);

	ClassRegistry::bind_method(D_METHOD("set_walk_speed", "speed"), &BodyController3D::set_walk_speed);
	ClassRegistry::bind_method(D_METHOD("get_walk_speed"), &BodyController3D::get_walk_speed);
	ClassRegistry::bind_method(D_METHOD("set_sprint_scale", "scale"), &BodyController3D::set_sprint_scale);
	ClassRegistry::bind_method(D_METHOD("get_sprint_scale"), &BodyController3D::get_sprint_scale);
	ClassRegistry::bind_method(D_METHOD("set_ground_acceleration", "acceleration"), &BodyController3D::set_ground_acceleration);
	ClassRegistry::bind_method(D_METHOD("get_ground_acceleration"), &BodyController3D::get_ground_acceleration);
	ClassRegistry::bind_method(D_METHOD("set_air_acceleration", "acceleration"), &BodyController3D::set_air_acceleration);
	ClassRegistry::bind_method(D_METHOD("get_air_acceleration"), &BodyController3D::get_air_acceleration);
	ClassRegistry::bind_method(D_METHOD("set_gravity", "gravity"), &BodyController3D::set_gravity);
	ClassRegistry::bind_method(D_METHOD("get_gravity"), &BodyController3D::get_gravity);
	ClassRegistry::bind_method(D_METHOD("set_jump_speed", "speed"), &BodyController3D::set_jump_speed);
	ClassRegistry::bind_method(D_METHOD("get_jump_speed"), &BodyController3D::get_jump_speed);
	ClassRegistry::bind_method(D_METHOD("set_coyote_time", "time"), &BodyController3D::set_coyote_time);
	ClassRegistry::bind_method(D_METHOD("get_coyote_time"), &BodyController3D::get_coyote_time);
	ClassRegistry::bind_method(D_METHOD("set_jump_buffer_time", "time"), &BodyController3D::set_jump_buffer_time);
	ClassRegistry::bind_method(D_METHOD("get_jump_buffer_time"), &BodyController3D::get_jump_buffer_time);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "frozen"), "set_frozen", "is_frozen");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "pitch_limit", PROPERTY_HINT_RANGE, "0,90,0.1,radians_as_degrees"), "set_pitch_limit", "get_pitch_limit");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "walk_speed", PROPERTY_HINT_RANGE, "0,50,0.01,or_greater,suffix:m/s"), "set_walk_speed", "get_walk_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sprint_scale", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"), "set_sprint_scale", "get_sprint_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ground_acceleration", PROPERTY_HINT_RANGE, "0,200,0.01,or_greater,suffix:m/s" + String(U"²")), "set_ground_acceleration", "get_ground_acceleration");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "air_acceleration", PROPERTY_HINT_RANGE, "0,200,0.01,or_greater,suffix:m/s" + String(U"²")), "set_air_acceleration", "get_air_acceleration");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "gravity", PROPERTY_HINT_RANGE, "0,100,0.01,or_greater,suffix:m/s" + String(U"²")), "set_gravity", "get_gravity");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "jump_speed", PROPERTY_HINT_RANGE, "0,50,0.01,or_greater,suffix:m/s"), "set_jump_speed", "get_jump_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "coyote_time", PROPERTY_HINT_RANGE, "0,1,0.01,or_greater,suffix:s"), "set_coyote_time", "get_coyote_time");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "jump_buffer_time", PROPERTY_HINT_RANGE, "0,1,0.01,or_greater,suffix:s"), "set_jump_buffer_time", "get_jump_buffer_time");

	// Without these the doctool reads an abstract class's defaults from one subclass, which has its own pitch limit.
	const MotorSettings motor;
	ADD_PROPERTY_DEFAULT("frozen", false);
	ADD_PROPERTY_DEFAULT("pitch_limit", ViewAngles::PITCH_LIMIT);
	ADD_PROPERTY_DEFAULT("walk_speed", motor.walk_speed);
	ADD_PROPERTY_DEFAULT("sprint_scale", motor.sprint_scale);
	ADD_PROPERTY_DEFAULT("ground_acceleration", motor.ground_acceleration);
	ADD_PROPERTY_DEFAULT("air_acceleration", motor.air_acceleration);
	ADD_PROPERTY_DEFAULT("gravity", motor.gravity);
	ADD_PROPERTY_DEFAULT("jump_speed", motor.jump_speed);
	ADD_PROPERTY_DEFAULT("coyote_time", motor.coyote_time);
	ADD_PROPERTY_DEFAULT("jump_buffer_time", motor.jump_buffer_time);
}

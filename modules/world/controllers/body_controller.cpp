/**************************************************************************/
/*  body_controller.cpp                                                   */

#include "body_controller.h"

#include "noise_model.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/spatial/physics/collision_shape_spatial.h"

namespace {
constexpr float METERS_PER_FOOT = 0.3048f;
// Indexed by HeightPreset. The custom slot is never read.
constexpr float PRESET_HEIGHTS[] = { 0.0f, 3.0f * METERS_PER_FOOT, 4.0f * METERS_PER_FOOT, 5.0f * METERS_PER_FOOT, 6.0f * METERS_PER_FOOT, 7.0f * METERS_PER_FOOT };
// Keeps the capsule above zero height, so its proportions stay defined.
constexpr float MIN_HEIGHT = 0.3f;
} // namespace

void BodyController3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			body = _find_body();
			_fit_shape();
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

// The capsule is a child of the body and stands on the body origin. The radius keeps the proportion it had.
// A crouch shortens the capsule and leaves the radius alone, so the body is not narrower down there.
void BodyController3D::_fit_shape() {
	if (body == nullptr) {
		return;
	}
	for (int i = 0; i < body->get_child_count(); i++) {
		CollisionShape3D *holder = Object::cast_to<CollisionShape3D>(body->get_child(i));
		Ref<CapsuleShape3D> capsule = holder == nullptr ? Ref<CapsuleShape3D>() : Ref<CapsuleShape3D>(holder->get_shape());
		if (capsule.is_null() || capsule->get_height() <= 0.0f) {
			continue;
		}
		if (capsule != fitted_shape) {
			capsule = capsule->duplicate();
			holder->set_shape(capsule);
			fitted_shape = capsule;
			capsule_radius_ratio = capsule->get_radius() / capsule->get_height();
		}
		const float current = get_current_height();
		capsule->set_height(current);
		// A radius over half the height would stretch the capsule back, so a deep crouch narrows it instead.
		capsule->set_radius(MIN(height * capsule_radius_ratio, current * 0.5f));
		holder->set_position(Vector3(holder->get_position().x, current * 0.5f, holder->get_position().z));
		return;
	}
}

ControlInput BodyController3D::_build_input() const {
	if (frozen) {
		return ControlInput();
	}
	uint8_t held = uint8_t(pushed_buttons | latched_presses);
	// A spent body cannot sprint, however long the button stays down.
	if (stamina.exhausted) {
		held = uint8_t(held & ~ControlInput::BUTTON_SPRINT);
	}
	return ControlInput(move, held, last_tick_buttons);
}

void BodyController3D::_consume_input() {
	last_tick_buttons = uint8_t(pushed_buttons | latched_presses);
	latched_presses = 0;
}

void BodyController3D::set_height(float in_height_arg) {
	height = MAX(in_height_arg, MIN_HEIGHT);
	// Controllers under a switch share one body, so only the active one may resize it.
	if (active) {
		_fit_shape();
		apply_view();
	}
}

void BodyController3D::set_height_preset(HeightPreset in_preset) {
	if (in_preset != HEIGHT_CUSTOM) {
		set_height(PRESET_HEIGHTS[in_preset]);
	}
}

BodyController3D::HeightPreset BodyController3D::get_height_preset() const {
	for (int preset = HEIGHT_THREE_FEET; preset <= HEIGHT_SEVEN_FEET; preset++) {
		if (Math::is_equal_approx(height, PRESET_HEIGHTS[preset])) {
			return HeightPreset(preset);
		}
	}
	return HEIGHT_CUSTOM;
}

// The capsule would grow upward from the floor by the height the crouch took away.
bool BodyController3D::_is_ceiling_low() const {
	return body->test_move(body->get_global_transform(), Vector3(0.0f, height - get_current_height(), 0.0f));
}

void BodyController3D::_update_crouch(const ControlInput &in_input, float in_step_time) {
	crouch_wanted = CrouchMath::wants_crouch(crouch, crouch_wanted, in_input);
	// The ceiling is asked only while the body is down and wants up, so a standing body pays nothing.
	crouching = crouch_wanted || (crouch_amount > 0.0f && _is_ceiling_low());
	const float amount = CrouchMath::advance(crouch, crouch_amount, crouching, in_step_time);
	if (amount == crouch_amount) {
		return;
	}
	crouch_amount = amount;
	_fit_shape();
	apply_view();
}

void BodyController3D::_reset_crouch() {
	crouch_wanted = false;
	crouching = false;
	crouch_amount = 0.0f;
}

void BodyController3D::_update_stamina(const ControlInput &in_input, float in_step_time) {
	sprinting = in_input.is_held(ControlInput::BUTTON_SPRINT) && !in_input.get_move().is_zero_approx() && crouch_amount < MAX_SPRINT_CROUCH;
	stamina = StaminaPool::step(stamina_settings, stamina, sprinting, in_step_time);
	if (stamina.became_exhausted) {
		emit_signal(CACHED_NAME("exhausted"));
	}
	if (stamina.recovered) {
		emit_signal(CACHED_NAME("recovered"));
	}
}

void BodyController3D::_track_landing(bool in_was_on_floor, float in_fall_speed) {
	const bool landed = !in_was_on_floor && body->is_on_floor() && in_fall_speed >= MIN_LANDING_SPEED;
	landing_speed = landed ? in_fall_speed : 0.0f;
	if (landed) {
		emit_signal(CACHED_NAME("landed"), in_fall_speed);
	}
}

float BodyController3D::get_current_noise_radius() const {
	if (body == nullptr || settings.walk_speed <= 0.0f) {
		return 0.0f;
	}
	const Vector3 velocity = body->get_velocity();
	const float speed_ratio = Vector2(velocity.x, velocity.z).length() / settings.walk_speed;
	return NoiseModel::radius(walk_noise_radius, speed_ratio, sprinting, crouching);
}

void BodyController3D::tick(double in_delta_arg) {
	if (!active || body == nullptr) {
		return;
	}
	const ControlInput input = _build_input();
	_consume_input();
	// A frozen body keeps its pose, so a cutscene does not stand a crouched player up.
	if (!frozen) {
		_update_crouch(input, float(in_delta_arg));
	}
	_update_stamina(input, float(in_delta_arg));

	const MotorFrame frame{ input, get_wish_direction(input), body->is_on_floor(), float(in_delta_arg), crouch_amount };
	motor_state = MovementMotor::step(settings, motor_state, frame);
	// The fall speed is read before the move, because the floor takes it away.
	const float fall_speed = -motor_state.velocity.y;
	body->set_velocity(motor_state.velocity);
	body->move_and_slide();
	motor_state.velocity = body->get_velocity();
	_track_landing(frame.on_floor, fall_speed);
	after_move(input, float(in_delta_arg));
}

void BodyController3D::set_input(const Vector2 &in_move, bool in_jump, bool in_sprint, bool in_crouch) {
	// A sampler may feed every controller under a switch. Only the active one listens.
	if (!active) {
		return;
	}
	move = in_move;
	const uint8_t held = uint8_t((in_jump ? ControlInput::BUTTON_JUMP : 0) | (in_sprint ? ControlInput::BUTTON_SPRINT : 0) | (in_crouch ? ControlInput::BUTTON_CROUCH : 0));
	latched_presses |= uint8_t(held & ~pushed_buttons);
	pushed_buttons = held;
}

void BodyController3D::look(const Vector2 &in_delta_arg) {
	// A resting stick calls this every frame, so a zero turn must cost nothing.
	// An inactive controller must not turn the shared body or boom.
	if (!active || in_delta_arg == Vector2()) {
		return;
	}
	view = view.rotated(in_delta_arg, pitch_limit);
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
	// shortcut: a body stands up at once on a switch, so under a low ceiling it can clip. Carry the crouch in ControllerState to upgrade.
	_reset_crouch();
	_fit_shape();
	on_activate();
}

void BodyController3D::deactivate() {
	// The shared capsule goes back to full height, so the next controller reads its proportions as authored.
	if (crouch_amount > 0.0f) {
		_reset_crouch();
		_fit_shape();
	}
	active = false;
}

ControllerState BodyController3D::capture_state() const {
	return { body == nullptr ? Vector3() : body->get_global_position(), motor_state.velocity, view };
}

void BodyController3D::adopt_state(const ControllerState &in_state_arg) {
	if (body != nullptr) {
		body->set_global_position(in_state_arg.position);
	}
	motor_state.velocity = in_state_arg.velocity;
	// This controller may allow less pitch than the one the state came from.
	view = in_state_arg.view.rotated(Vector2(), pitch_limit);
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
	ClassRegistry::bind_method(D_METHOD("set_input", "move", "jump", "sprint", "crouch"), &BodyController3D::set_input, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("look", "delta"), &BodyController3D::look);
	ClassRegistry::bind_method(D_METHOD("is_active"), &BodyController3D::is_active);

	ClassRegistry::bind_method(D_METHOD("set_height", "height"), &BodyController3D::set_height);
	ClassRegistry::bind_method(D_METHOD("get_height"), &BodyController3D::get_height);
	ClassRegistry::bind_method(D_METHOD("get_current_height"), &BodyController3D::get_current_height);
	ClassRegistry::bind_method(D_METHOD("get_crouch_amount"), &BodyController3D::get_crouch_amount);
	ClassRegistry::bind_method(D_METHOD("is_crouching"), &BodyController3D::is_crouching);
	ClassRegistry::bind_method(D_METHOD("set_height_preset", "preset"), &BodyController3D::set_height_preset);
	ClassRegistry::bind_method(D_METHOD("get_height_preset"), &BodyController3D::get_height_preset);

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
	ClassRegistry::bind_method(D_METHOD("set_crouch_height_scale", "scale"), &BodyController3D::set_crouch_height_scale);
	ClassRegistry::bind_method(D_METHOD("get_crouch_height_scale"), &BodyController3D::get_crouch_height_scale);
	ClassRegistry::bind_method(D_METHOD("set_crouch_speed_scale", "scale"), &BodyController3D::set_crouch_speed_scale);
	ClassRegistry::bind_method(D_METHOD("get_crouch_speed_scale"), &BodyController3D::get_crouch_speed_scale);
	ClassRegistry::bind_method(D_METHOD("set_crouch_time", "time"), &BodyController3D::set_crouch_time);
	ClassRegistry::bind_method(D_METHOD("get_crouch_time"), &BodyController3D::get_crouch_time);
	ClassRegistry::bind_method(D_METHOD("set_crouch_toggle", "toggle"), &BodyController3D::set_crouch_toggle);
	ClassRegistry::bind_method(D_METHOD("is_crouch_toggle"), &BodyController3D::is_crouch_toggle);
	ClassRegistry::bind_method(D_METHOD("set_sprint_seconds", "seconds"), &BodyController3D::set_sprint_seconds);
	ClassRegistry::bind_method(D_METHOD("get_sprint_seconds"), &BodyController3D::get_sprint_seconds);
	ClassRegistry::bind_method(D_METHOD("set_sprint_refill_seconds", "seconds"), &BodyController3D::set_sprint_refill_seconds);
	ClassRegistry::bind_method(D_METHOD("get_sprint_refill_seconds"), &BodyController3D::get_sprint_refill_seconds);
	ClassRegistry::bind_method(D_METHOD("set_walk_noise_radius", "radius"), &BodyController3D::set_walk_noise_radius);
	ClassRegistry::bind_method(D_METHOD("get_walk_noise_radius"), &BodyController3D::get_walk_noise_radius);
	ClassRegistry::bind_method(D_METHOD("is_sprinting"), &BodyController3D::is_sprinting);
	ClassRegistry::bind_method(D_METHOD("get_stamina_ratio"), &BodyController3D::get_stamina_ratio);
	ClassRegistry::bind_method(D_METHOD("get_current_noise_radius"), &BodyController3D::get_current_noise_radius);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height", PROPERTY_HINT_RANGE, "0.3,3,0.01,or_greater,suffix:m"), "set_height", "get_height");
	// Not stored, because the preset is read back from the height.
	ADD_PROPERTY(PropertyInfo(Variant::INT, "height_preset", PROPERTY_HINT_ENUM, "Custom,3 ft,4 ft,5 ft,6 ft,7 ft", PROPERTY_USAGE_EDITOR), "set_height_preset", "get_height_preset");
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
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "crouch_height_scale", PROPERTY_HINT_RANGE, "0.2,1,0.01"), "set_crouch_height_scale", "get_crouch_height_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "crouch_speed_scale", PROPERTY_HINT_RANGE, "0,1,0.01,or_greater"), "set_crouch_speed_scale", "get_crouch_speed_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "crouch_time", PROPERTY_HINT_RANGE, "0,2,0.01,or_greater,suffix:s"), "set_crouch_time", "get_crouch_time");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "crouch_toggle"), "set_crouch_toggle", "is_crouch_toggle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sprint_seconds", PROPERTY_HINT_RANGE, "0,60,0.1,or_greater,suffix:s"), "set_sprint_seconds", "get_sprint_seconds");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sprint_refill_seconds", PROPERTY_HINT_RANGE, "0,60,0.1,or_greater,suffix:s"), "set_sprint_refill_seconds", "get_sprint_refill_seconds");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "walk_noise_radius", PROPERTY_HINT_RANGE, "0,100,0.1,or_greater,suffix:m"), "set_walk_noise_radius", "get_walk_noise_radius");

	ADD_SIGNAL(MethodInfo("exhausted"));
	ADD_SIGNAL(MethodInfo("recovered"));
	ADD_SIGNAL(MethodInfo("landed", PropertyInfo(Variant::FLOAT, "fall_speed")));

	// Without these the doctool reads an abstract class's defaults from one subclass, which has its own pitch limit.
	const MotorSettings motor;
	const CrouchSettings crouch_defaults;
	const StaminaSettings stamina_defaults;
	ADD_PROPERTY_DEFAULT("height", DEFAULT_HEIGHT);
	ADD_PROPERTY_DEFAULT("height_preset", int(HEIGHT_CUSTOM));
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
	ADD_PROPERTY_DEFAULT("crouch_height_scale", crouch_defaults.height_scale);
	ADD_PROPERTY_DEFAULT("crouch_speed_scale", motor.crouch_scale);
	ADD_PROPERTY_DEFAULT("crouch_time", crouch_defaults.transition_time);
	ADD_PROPERTY_DEFAULT("crouch_toggle", crouch_defaults.toggle);
	ADD_PROPERTY_DEFAULT("sprint_seconds", stamina_defaults.sprint_seconds);
	ADD_PROPERTY_DEFAULT("sprint_refill_seconds", stamina_defaults.refill_seconds);
	ADD_PROPERTY_DEFAULT("walk_noise_radius", 0.0f);

	BIND_ENUM_VALUE(HEIGHT_CUSTOM);
	BIND_ENUM_VALUE(HEIGHT_THREE_FEET);
	BIND_ENUM_VALUE(HEIGHT_FOUR_FEET);
	BIND_ENUM_VALUE(HEIGHT_FIVE_FEET);
	BIND_ENUM_VALUE(HEIGHT_SIX_FEET);
	BIND_ENUM_VALUE(HEIGHT_SEVEN_FEET);
}

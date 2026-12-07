/**************************************************************************/
/*  body_controller.h                                                     */

#pragma once

#include "crouch_math.h"
#include "movement_motor.h"
#include "noise_model.h"
#include "stamina_pool.h"
#include "view_angles.h"

#include "scene/resources/spatial/capsule_shape_spatial.h"
#include "scene/spatial/physics/character_body_spatial.h"
#include "scene/stage/entity.h"

struct ControllerState {
	Vector3 position;
	Vector3 velocity;
	ViewAngles view;
};

class BodyController3D : public Entity {
	ORBLIT_CLASS(BodyController3D, Entity);

public:
	enum HeightPreset {
		HEIGHT_CUSTOM,
		HEIGHT_THREE_FEET,
		HEIGHT_FOUR_FEET,
		HEIGHT_FIVE_FEET,
		HEIGHT_SIX_FEET,
		HEIGHT_SEVEN_FEET
	};

	static constexpr float DEFAULT_HEIGHT = 1.8f;
	// Below this a crouch would squash the body to a sliver.
	static constexpr float MIN_CROUCH_HEIGHT_SCALE = 0.2f;
	// A slower drop is a step, not a landing.
	static constexpr float MIN_LANDING_SPEED = 2.0f;
	// Past this share of a crouch the body is too low to sprint.
	static constexpr float MAX_SPRINT_CROUCH = 0.5f;

private:
	MotorSettings settings;
	MotorState motor_state;
	CrouchSettings crouch;
	StaminaSettings stamina_settings;
	StaminaState stamina;
	float walk_noise_radius = 0.0f;
	bool sprinting = false;
	// The speed of the fall the last tick ended, or zero if it ended none.
	float landing_speed = 0.0f;
	ViewAngles view;
	CharacterBody3D *body = nullptr;
	// The capsule this controller resized. A shape shared with another body is copied once, so each body keeps its own height.
	Ref<CapsuleShape3D> fitted_shape;
	// The capsule radius over the standing height, read once from the capsule as authored.
	float capsule_radius_ratio = 0.0f;
	float pitch_limit = ViewAngles::PITCH_LIMIT;
	float height = DEFAULT_HEIGHT;
	bool active = true;
	bool frozen = false;
	// What the player asked for, apart from what a low ceiling allows.
	bool crouch_wanted = false;
	bool crouching = false;
	// From zero (standing) to one (fully crouched).
	float crouch_amount = 0.0f;

	Vector2 move;
	uint8_t pushed_buttons = 0;
	// A press that ends before the next tick still counts as a press.
	uint8_t latched_presses = 0;
	uint8_t last_tick_buttons = 0;

	CharacterBody3D *_find_body() const;
	void _fit_shape();
	bool _is_ceiling_low() const;
	void _update_crouch(const ControlInput &in_input, float in_step_time);
	void _reset_crouch();
	void _update_stamina(const ControlInput &in_input, float in_step_time);
	void _track_landing(bool in_was_on_floor, float in_fall_speed);
	ControlInput _build_input() const;
	void _consume_input();

protected:
	void _notification(int in_what);
	static void register_members();

	virtual Vector3 get_wish_direction(const ControlInput &in_input) const = 0;
	// Called the moment the view changes, so the camera never lags the mouse.
	virtual void apply_view() {}
	// Called when the controller becomes the active one, so it can take the camera.
	virtual void on_activate() {}
	// Called after the body has moved, with the velocity the move left it.
	virtual void after_move(const ControlInput &, float) {}

	CharacterBody3D *get_body() const { return body; }
	// Eyes sit a little below the top of the head, and drop with a crouch.
	float get_eye_height() const { return get_current_height() * 0.9f; }
	// The speed of the fall that the last tick ended on the floor. Zero when it ended none.
	float get_landing_speed() const { return landing_speed; }

public:
	void tick(double in_delta_arg);

	void set_input(const Vector2 &in_move, bool in_jump, bool in_sprint, bool in_crouch = false);
	void look(const Vector2 &in_delta_arg);

	void activate();
	void deactivate();
	bool is_active() const { return active; }
	ControllerState capture_state() const;
	void adopt_state(const ControllerState &in_state_arg);
	const ViewAngles &get_view() const { return view; }

	void set_frozen(bool in_frozen) { frozen = in_frozen; }
	bool is_frozen() const { return frozen; }

	void set_height(float in_height_arg);
	float get_height() const { return height; }
	// The standing height shrunk by the crouch, which is the height the capsule has now.
	float get_current_height() const { return CrouchMath::height_at(crouch, height, crouch_amount); }
	float get_crouch_amount() const { return crouch_amount; }
	// True while the player holds the crouch or a low ceiling keeps the body down.
	bool is_crouching() const { return crouching; }
	void set_height_preset(HeightPreset in_preset);
	HeightPreset get_height_preset() const;

	void set_pitch_limit(float in_limit) { pitch_limit = CLAMP(in_limit, 0.0f, ViewAngles::PITCH_LIMIT); }
	float get_pitch_limit() const { return pitch_limit; }

	void set_walk_speed(float in_speed) { settings.walk_speed = MAX(in_speed, 0.0f); }
	float get_walk_speed() const { return settings.walk_speed; }
	void set_sprint_scale(float in_scale) { settings.sprint_scale = MAX(in_scale, 0.0f); }
	float get_sprint_scale() const { return settings.sprint_scale; }
	void set_ground_acceleration(float in_acceleration) { settings.ground_acceleration = MAX(in_acceleration, 0.0f); }
	float get_ground_acceleration() const { return settings.ground_acceleration; }
	void set_air_acceleration(float in_acceleration) { settings.air_acceleration = MAX(in_acceleration, 0.0f); }
	float get_air_acceleration() const { return settings.air_acceleration; }
	void set_gravity(float in_gravity) { settings.gravity = MAX(in_gravity, 0.0f); }
	float get_gravity() const { return settings.gravity; }
	void set_jump_speed(float in_speed) { settings.jump_speed = MAX(in_speed, 0.0f); }
	float get_jump_speed() const { return settings.jump_speed; }
	void set_coyote_time(float in_time) { settings.coyote_time = MAX(in_time, 0.0f); }
	float get_coyote_time() const { return settings.coyote_time; }
	void set_jump_buffer_time(float in_time) { settings.jump_buffer_time = MAX(in_time, 0.0f); }
	float get_jump_buffer_time() const { return settings.jump_buffer_time; }
	void set_crouch_height_scale(float in_scale) { crouch.height_scale = CLAMP(in_scale, MIN_CROUCH_HEIGHT_SCALE, 1.0f); }
	float get_crouch_height_scale() const { return crouch.height_scale; }
	void set_crouch_speed_scale(float in_scale) { settings.crouch_scale = MAX(in_scale, 0.0f); }
	float get_crouch_speed_scale() const { return settings.crouch_scale; }
	void set_crouch_time(float in_time) { crouch.transition_time = MAX(in_time, 0.0f); }
	float get_crouch_time() const { return crouch.transition_time; }
	void set_crouch_toggle(bool in_toggle) { crouch.toggle = in_toggle; }
	bool is_crouch_toggle() const { return crouch.toggle; }

	void set_sprint_seconds(float in_seconds) { stamina_settings.sprint_seconds = MAX(in_seconds, 0.0f); }
	float get_sprint_seconds() const { return stamina_settings.sprint_seconds; }
	void set_sprint_refill_seconds(float in_seconds) { stamina_settings.refill_seconds = MAX(in_seconds, 0.0f); }
	float get_sprint_refill_seconds() const { return stamina_settings.refill_seconds; }
	void set_walk_noise_radius(float in_radius) { walk_noise_radius = MAX(in_radius, 0.0f); }
	float get_walk_noise_radius() const { return walk_noise_radius; }

	// True while the body moves with the sprint button held and enough stamina left.
	bool is_sprinting() const { return sprinting; }
	// From zero (spent) to one (full).
	float get_stamina_ratio() const { return stamina.amount; }
	// How far the body can be heard right now, in meters.
	float get_current_noise_radius() const;

	PackedStringArray get_configuration_warnings() const override;
};

DECLARE_VARIANT_ENUM(BodyController3D::HeightPreset);

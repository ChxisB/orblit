/**************************************************************************/
/*  body_controller.h                                                     */

#pragma once

#include "movement_motor.h"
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

private:
	MotorSettings settings;
	MotorState motor_state;
	ViewAngles view;
	CharacterBody3D *body = nullptr;
	// The capsule this controller resized. A shape shared with another body is copied once, so each body keeps its own height.
	Ref<CapsuleShape3D> fitted_shape;
	float pitch_limit = ViewAngles::PITCH_LIMIT;
	float height = DEFAULT_HEIGHT;
	bool active = true;
	bool frozen = false;

	Vector2 move;
	uint8_t pushed_buttons = 0;
	// A press that ends before the next tick still counts as a press.
	uint8_t latched_presses = 0;
	uint8_t last_tick_buttons = 0;

	CharacterBody3D *_find_body() const;
	void _fit_shape();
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
	virtual void after_move(float in_delta_arg) {}

	CharacterBody3D *get_body() const { return body; }
	// Eyes sit a little below the top of the head.
	float get_eye_height() const { return height * 0.9f; }

public:
	void tick(double in_delta_arg);

	void set_input(const Vector2 &in_move, bool in_jump, bool in_sprint);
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

	PackedStringArray get_configuration_warnings() const override;
};

DECLARE_VARIANT_ENUM(BodyController3D::HeightPreset);

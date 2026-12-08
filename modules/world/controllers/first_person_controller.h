/**************************************************************************/
/*  first_person_controller.h                                             */

#pragma once

#include "body_controller.h"
#include "camera_trauma.h"
#include "entity_ref.h"
#include "eye_motion.h"

#include "scene/spatial/entity_spatial.h"

class FirstPersonController3D final : public BodyController3D {
	ORBLIT_CLASS(FirstPersonController3D, BodyController3D);

	EntityPath camera_path;
	EntityRef<Entity3D> camera;

	EyeSettings eye_settings;
	EyeState eye_state;
	EyePose eye_pose;
	TraumaState trauma;
	float shake_angle = 0.0f;
	// Seconds the shown view takes to catch up with the true view. Zero shows the true view at once.
	float look_smoothing = 0.0f;
	ViewAngles shown_view;
	float lean_target = 0.0f;
	// The degrees of sprint widening now on the camera, so they can be taken off again.
	float fov_offset = 0.0f;
	// The hardest landing since the last frame.
	float pending_landing = 0.0f;

	void _resolve_camera();
	bool _has_camera_off_body() const;
	const ViewAngles &_get_shown_view() const;
	void _step_eye(float in_delta_arg);
	void _ease_view(float in_delta_arg);
	void _apply_fov(float in_degrees);
	// Runs once a rendered frame, because the eye moves with the screen and not with the physics step.
	void _on_frame(double in_delta_arg);

protected:
	void _notification(int in_what);
	static void register_members();

	Vector3 get_wish_direction(const ControlInput &in_input) const override;
	void apply_view() override;
	void on_activate() override;
	void after_move(const ControlInput &, float) override;

public:
	FirstPersonController3D();

	void set_camera(const EntityPath &in_path);
	EntityPath get_camera() const { return camera_path; }

	// Adds a shake that grows with the square of the total, so a few small scares stay mild.
	void add_trauma(float in_amount) { trauma = CameraTrauma::add(trauma, in_amount); }
	// From minus one (left) to one (right). The eye leans toward it.
	void set_lean(float in_lean) { lean_target = CLAMP(in_lean, -1.0f, 1.0f); }
	float get_lean() const { return lean_target; }

	void set_bob_amount(float in_meters) { eye_settings.bob_amount = MAX(in_meters, 0.0f); }
	float get_bob_amount() const { return eye_settings.bob_amount; }
	void set_bob_step_rate(float in_rate) { eye_settings.step_rate = MAX(in_rate, 0.0f); }
	float get_bob_step_rate() const { return eye_settings.step_rate; }
	void set_landing_dip(float in_meters) { eye_settings.landing_dip = MAX(in_meters, 0.0f); }
	float get_landing_dip() const { return eye_settings.landing_dip; }
	void set_tilt_angle(float in_radians) { eye_settings.tilt_angle = MAX(in_radians, 0.0f); }
	float get_tilt_angle() const { return eye_settings.tilt_angle; }
	void set_lean_angle(float in_radians) { eye_settings.lean_angle = MAX(in_radians, 0.0f); }
	float get_lean_angle() const { return eye_settings.lean_angle; }
	void set_lean_distance(float in_meters) { eye_settings.lean_distance = MAX(in_meters, 0.0f); }
	float get_lean_distance() const { return eye_settings.lean_distance; }
	void set_sprint_fov(float in_degrees) { eye_settings.sprint_fov = MAX(in_degrees, 0.0f); }
	float get_sprint_fov() const { return eye_settings.sprint_fov; }
	void set_shake_angle(float in_radians) { shake_angle = MAX(in_radians, 0.0f); }
	float get_shake_angle() const { return shake_angle; }
	void set_look_smoothing(float in_seconds);
	float get_look_smoothing() const { return look_smoothing; }

	PackedStringArray get_configuration_warnings() const override;
};

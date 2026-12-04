/**************************************************************************/
/*  third_person_controller.h                                             */

#pragma once

#include "body_controller.h"
#include "camera_boom.h"
#include "entity_ref.h"

class ThirdPersonController3D final : public BodyController3D {
	ORBLIT_CLASS(ThirdPersonController3D, BodyController3D);

	EntityPath boom_path;
	EntityRef<CameraBoom3D> boom;
	float turn_speed = 10.0f;
	bool face_camera = false;

	void _resolve_boom();

protected:
	void _notification(int in_what);
	static void register_members();

	Vector3 get_wish_direction(const ControlInput &in_input) const override;
	void apply_view() override;
	void on_activate() override;
	void after_move(float in_delta_arg) override;

public:
	ThirdPersonController3D();

	void set_boom(const EntityPath &in_path);
	EntityPath get_boom() const { return boom_path; }

	void set_turn_speed(float in_speed) { turn_speed = MAX(in_speed, 0.0f); }
	float get_turn_speed() const { return turn_speed; }
	void set_face_camera(bool in_face) { face_camera = in_face; }
	bool is_face_camera() const { return face_camera; }

	PackedStringArray get_configuration_warnings() const override;
};

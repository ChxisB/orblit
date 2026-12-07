/**************************************************************************/
/*  third_person_controller.h                                             */

#pragma once

#include "body_controller.h"
#include "camera_boom.h"
#include "entity_ref.h"

class ThirdPersonController3D final : public BodyController3D {
	ORBLIT_CLASS(ThirdPersonController3D, BodyController3D);

public:
	enum ControlStyle {
		STYLE_CAMERA_RELATIVE,
		STYLE_TANK
	};

private:
	EntityPath boom_path;
	EntityRef<CameraBoom3D> boom;
	ControlStyle control_style = STYLE_CAMERA_RELATIVE;
	float turn_speed = 10.0f;
	float tank_turn_speed = 2.5f;
	bool face_camera = false;

	void _resolve_boom();
	void _turn_with_input(float in_side, float in_delta_arg);
	void _turn_toward_travel(float in_delta_arg);

protected:
	void _notification(int in_what);
	static void register_members();

	Vector3 get_wish_direction(const ControlInput &in_input) const override;
	void apply_view() override;
	void on_activate() override;
	void after_move(const ControlInput &in_input, float in_delta_arg) override;

public:
	ThirdPersonController3D();

	void set_boom(const EntityPath &in_path);
	EntityPath get_boom() const { return boom_path; }

	void set_control_style(ControlStyle in_style) { control_style = in_style; }
	ControlStyle get_control_style() const { return control_style; }
	void set_turn_speed(float in_speed) { turn_speed = MAX(in_speed, 0.0f); }
	float get_turn_speed() const { return turn_speed; }
	void set_tank_turn_speed(float in_speed) { tank_turn_speed = MAX(in_speed, 0.0f); }
	float get_tank_turn_speed() const { return tank_turn_speed; }
	void set_face_camera(bool in_face) { face_camera = in_face; }
	bool is_face_camera() const { return face_camera; }

	PackedStringArray get_configuration_warnings() const override;
};

DECLARE_VARIANT_ENUM(ThirdPersonController3D::ControlStyle);

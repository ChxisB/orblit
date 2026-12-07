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
	void _turn_with_input(float p_side, float p_delta);
	void _turn_toward_travel(float p_delta);

protected:
	void _notification(int p_what);
	static void register_members();

	Vector3 get_wish_direction(const ControlInput &p_input) const override;
	void apply_view() override;
	void on_activate() override;
	void after_move(const ControlInput &p_input, float p_delta) override;

public:
	ThirdPersonController3D();

	void set_boom(const EntityPath &p_path);
	EntityPath get_boom() const { return boom_path; }

	void set_control_style(ControlStyle p_style) { control_style = p_style; }
	ControlStyle get_control_style() const { return control_style; }
	void set_turn_speed(float p_speed) { turn_speed = MAX(p_speed, 0.0f); }
	float get_turn_speed() const { return turn_speed; }
	void set_tank_turn_speed(float p_speed) { tank_turn_speed = MAX(p_speed, 0.0f); }
	float get_tank_turn_speed() const { return tank_turn_speed; }
	void set_face_camera(bool p_face) { face_camera = p_face; }
	bool is_face_camera() const { return face_camera; }

	PackedStringArray get_configuration_warnings() const override;
};

VARIANT_ENUM_CAST(ThirdPersonController3D::ControlStyle);

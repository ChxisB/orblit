/**************************************************************************/
/*  first_person_controller.h                                             */

#pragma once

#include "body_controller.h"
#include "entity_ref.h"

#include "scene/spatial/camera_spatial.h"

class FirstPersonController3D final : public BodyController3D {
	ORBLIT_CLASS(FirstPersonController3D, BodyController3D);

	EntityPath camera_path;
	EntityRef<Camera3D> camera;
	float eye_height = 1.6f;

	void _resolve_camera();
	bool _has_camera_off_body() const;

protected:
	void _notification(int p_what);
	static void register_members();

	Vector3 get_wish_direction(const ControlInput &p_input) const override;
	void apply_view() override;
	void on_activate() override;

public:
	FirstPersonController3D();

	void set_camera(const EntityPath &p_path);
	EntityPath get_camera() const { return camera_path; }

	void set_eye_height(float p_height);
	float get_eye_height() const { return eye_height; }

	PackedStringArray get_configuration_warnings() const override;
};

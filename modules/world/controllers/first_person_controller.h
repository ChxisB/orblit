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

	void _resolve_camera();
	bool _has_camera_off_body() const;

protected:
	void _notification(int in_what);
	static void register_members();

	Vector3 get_wish_direction(const ControlInput &in_input) const override;
	void apply_view() override;
	void on_activate() override;

public:
	FirstPersonController3D();

	void set_camera(const EntityPath &in_path);
	EntityPath get_camera() const { return camera_path; }

	PackedStringArray get_configuration_warnings() const override;
};

/**************************************************************************/
/*  camera_boom.h                                                         */

#pragma once

#include "scene/resources/spatial/sphere_shape_spatial.h"
#include "scene/spatial/entity_spatial.h"
#include "systems/physics_spatial/physics_system_spatial_types.h"

class CameraBoom3D final : public Entity3D {
	ORBLIT_CLASS(CameraBoom3D, Entity3D);

	float length = 4.0f;
	Vector2 shoulder_offset;
	float probe_radius = 0.2f;
	uint32_t mask = 1;
	float margin = 0.05f;
	float ease_speed = 8.0f;

	Ref<SphereShape3D> probe;
	// Reused by every sweep, so a frame allocates nothing. Only the transform and motion change.
	mutable PS3DT::ShapeParameters sweep;
	float hit_length = 0.0f;
	bool has_followed = false;

	void _collect_excluded();
	float _get_reach(const Vector3 &in_pivot, const Vector3 &in_target) const;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	CameraBoom3D();

	// Call once a frame, after the pivot has moved.
	void follow(float in_delta_arg);

	float get_hit_length() const { return hit_length; }
	// The first spatial child, the node the boom holds. Usually a camera.
	Entity3D *get_held() const;

	void set_length(float in_length_arg) { length = MAX(in_length_arg, 0.0f); }
	float get_length() const { return length; }
	void set_shoulder_offset(const Vector2 &in_offset_arg) { shoulder_offset = in_offset_arg; }
	Vector2 get_shoulder_offset() const { return shoulder_offset; }
	void set_probe_radius(float in_radius);
	float get_probe_radius() const { return probe_radius; }
	void set_mask(uint32_t in_mask_arg);
	uint32_t get_mask() const { return mask; }
	void set_margin(float in_margin) { margin = MAX(in_margin, 0.0f); }
	float get_margin() const { return margin; }
	void set_ease_speed(float in_speed) { ease_speed = MAX(in_speed, 0.0f); }
	float get_ease_speed() const { return ease_speed; }
};

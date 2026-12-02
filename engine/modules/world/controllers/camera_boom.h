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
	float _get_reach(const Vector3 &p_pivot, const Vector3 &p_target) const;

protected:
	void _notification(int p_what);
	static void register_members();

public:
	CameraBoom3D();

	// Call once a frame, after the pivot has moved.
	void follow(float p_delta);

	float get_hit_length() const { return hit_length; }
	// The first spatial child, the node the boom holds. Usually a camera.
	Entity3D *get_held() const;

	void set_length(float p_length) { length = MAX(p_length, 0.0f); }
	float get_length() const { return length; }
	void set_shoulder_offset(const Vector2 &p_offset) { shoulder_offset = p_offset; }
	Vector2 get_shoulder_offset() const { return shoulder_offset; }
	void set_probe_radius(float p_radius);
	float get_probe_radius() const { return probe_radius; }
	void set_mask(uint32_t p_mask);
	uint32_t get_mask() const { return mask; }
	void set_margin(float p_margin) { margin = MAX(p_margin, 0.0f); }
	float get_margin() const { return margin; }
	void set_ease_speed(float p_speed) { ease_speed = MAX(p_speed, 0.0f); }
	float get_ease_speed() const { return ease_speed; }
};

/**************************************************************************/
/*  camera_boom.h                                                         */

#pragma once

#include "camera_trauma.h"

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
	bool swap_shoulder = false;
	float shoulder_swap_speed = 8.0f;
	float camera_lag = 0.0f;
	float shake_angle = 0.0f;

	// One while the offset is as set and minus one while it is mirrored. It eases between them.
	float shoulder_side = 1.0f;
	Vector3 trailing_pivot;
	TraumaState trauma;
	// The turn the shake last put on the held node, so the next frame swaps it for the new one.
	Vector3 applied_shake;

	Ref<SphereShape3D> probe;
	// Reused by every sweep, so a frame allocates nothing. Only the transform and motion change.
	mutable PS3DT::ShapeParameters sweep;
	float hit_length = 0.0f;
	bool has_followed = false;

	void _collect_excluded();
	float _get_reach(const Vector3 &p_pivot, const Vector3 &p_target) const;
	void _shake_held(float p_delta);

protected:
	void _notification(int p_what);
	static void register_members();

public:
	CameraBoom3D();

	// Call once a frame, after the pivot has moved.
	void follow(float p_delta);

	// Shakes the held node. The total is capped at one, falls away on its own and is scaled by shake_angle.
	void add_trauma(float p_amount) { trauma = CameraTrauma::add(trauma, p_amount); }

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
	void set_swap_shoulder(bool p_swap) { swap_shoulder = p_swap; }
	bool is_swap_shoulder() const { return swap_shoulder; }
	void set_shoulder_swap_speed(float p_speed) { shoulder_swap_speed = MAX(p_speed, 0.0f); }
	float get_shoulder_swap_speed() const { return shoulder_swap_speed; }
	void set_camera_lag(float p_lag) { camera_lag = MAX(p_lag, 0.0f); }
	float get_camera_lag() const { return camera_lag; }
	void set_shake_angle(float p_angle) { shake_angle = MAX(p_angle, 0.0f); }
	float get_shake_angle() const { return shake_angle; }
};

/**************************************************************************/
/*  virtual_camera.h                                                      */

#pragma once

#include "entity_ref.h"
#include "shot_math.h"

#include "core/string/entity_path.h"
#include "scene/animation/tween.h"
#include "scene/spatial/entity_spatial.h"

class VirtualCamera3D final : public Entity3D {
	ORBLIT_CLASS(VirtualCamera3D, Entity3D);

	int priority = 0;
	bool enabled = true;
	float fov = 75.0f;

	float blend_time = 0.5f;
	Tween::TransitionType blend_transition = Tween::TRANS_SINE;
	Tween::EaseType blend_ease = Tween::EASE_IN_OUT;

	EntityPath follow_path;
	EntityRef<Entity3D> follow;
	Vector3 follow_offset;
	float follow_speed = 8.0f;

	EntityPath look_path;
	EntityRef<Entity3D> look;
	float look_speed = 10.0f;

	uint64_t stamp = 0;
	bool has_stepped = false;
	bool leaving = false;

	void _resolve_targets();
	void _update_frame();
	void _announce_rank() const;

protected:
	void _notification(int p_what);
	static void register_members();

public:
	VirtualCamera3D();

	// Moves the shot toward its targets. The frame calls it, and a test can call it with any delta.
	void step(float p_delta);

	// A shot that is off, or on its way out of the stage, never wins the camera.
	bool is_contending() const { return enabled && !leaving; }
	ShotRank get_rank() const { return { priority, stamp }; }

	void set_priority(int p_priority);
	int get_priority() const { return priority; }
	// Turning a shot on takes the tie against shots of the same priority, even when it was on already.
	void set_enabled(bool p_enabled);
	bool is_enabled() const { return enabled; }
	void set_fov(float p_fov) { fov = CLAMP(p_fov, 1.0f, 179.0f); }
	float get_fov() const { return fov; }

	void set_blend_time(float p_seconds) { blend_time = MAX(p_seconds, 0.0f); }
	float get_blend_time() const { return blend_time; }
	void set_blend_transition(Tween::TransitionType p_transition) { blend_transition = p_transition; }
	Tween::TransitionType get_blend_transition() const { return blend_transition; }
	void set_blend_ease(Tween::EaseType p_ease) { blend_ease = p_ease; }
	Tween::EaseType get_blend_ease() const { return blend_ease; }

	void set_follow_target(const EntityPath &p_path);
	EntityPath get_follow_target() const { return follow_path; }
	void set_follow_offset(const Vector3 &p_offset) { follow_offset = p_offset; }
	Vector3 get_follow_offset() const { return follow_offset; }
	void set_follow_speed(float p_speed) { follow_speed = MAX(p_speed, 0.0f); }
	float get_follow_speed() const { return follow_speed; }

	void set_look_target(const EntityPath &p_path);
	EntityPath get_look_target() const { return look_path; }
	void set_look_speed(float p_speed) { look_speed = MAX(p_speed, 0.0f); }
	float get_look_speed() const { return look_speed; }
};

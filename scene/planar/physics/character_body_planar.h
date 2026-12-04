/**************************************************************************/
/*  character_body_planar.h                                                   */

#pragma once

#include "scene/planar/physics/kinematic_collision_planar.h"
#include "scene/planar/physics/physics_body_planar.h"

class CharacterBody2D : public PhysicsBody2D {
	ORBLIT_CLASS(CharacterBody2D, PhysicsBody2D);

public:
	enum MotionMode {
		MOTION_MODE_GROUNDED,
		MOTION_MODE_FLOATING,
	};
	enum PlatformOnLeave {
		PLATFORM_ON_LEAVE_ADD_VELOCITY,
		PLATFORM_ON_LEAVE_ADD_UPWARD_VELOCITY,
		PLATFORM_ON_LEAVE_DO_NOTHING,
	};
	bool move_and_slide();
	void apply_floor_snap();

	const Vector2 &get_velocity() const;
	void set_velocity(const Vector2 &in_velocity);

	bool is_on_floor() const;
	bool is_on_floor_only() const;
	bool is_on_wall() const;
	bool is_on_wall_only() const;
	bool is_on_ceiling() const;
	bool is_on_ceiling_only() const;
	const Vector2 &get_last_motion() const;
	Vector2 get_position_delta() const;
	const Vector2 &get_floor_normal() const;
	const Vector2 &get_wall_normal() const;
	const Vector2 &get_real_velocity() const;

	real_t get_floor_angle(const Vector2 &in_up_direction = Vector2(0.0, -1.0)) const;
	const Vector2 &get_platform_velocity() const;

	int get_slide_collision_count() const;
	PS2DT::MotionResult get_slide_collision(int in_bounce) const;

	void set_safe_margin(real_t in_margin);
	real_t get_safe_margin() const;

	bool is_floor_stop_on_slope_enabled() const;
	void set_floor_stop_on_slope_enabled(bool in_enabled);

	bool is_floor_constant_speed_enabled() const;
	void set_floor_constant_speed_enabled(bool in_enabled);

	bool is_floor_block_on_wall_enabled() const;
	void set_floor_block_on_wall_enabled(bool in_enabled);

	bool is_slide_on_ceiling_enabled() const;
	void set_slide_on_ceiling_enabled(bool in_enabled);

	int get_max_slides() const;
	void set_max_slides(int in_max_slides);

	real_t get_floor_max_angle() const;
	void set_floor_max_angle(real_t in_radians);

	real_t get_floor_snap_length();
	void set_floor_snap_length(real_t in_floor_snap_length);

	real_t get_wall_min_slide_angle() const;
	void set_wall_min_slide_angle(real_t in_radians);

	uint32_t get_platform_floor_layers() const;
	void set_platform_floor_layers(const uint32_t in_exclude_layer);

	uint32_t get_platform_wall_layers() const;
	void set_platform_wall_layers(const uint32_t in_exclude_layer);

	void set_motion_mode(MotionMode in_mode);
	MotionMode get_motion_mode() const;

	void set_platform_on_leave(PlatformOnLeave in_on_leave_velocity);
	PlatformOnLeave get_platform_on_leave() const;

	CharacterBody2D();

private:
	real_t margin = 0.08;
	MotionMode motion_mode = MOTION_MODE_GROUNDED;
	PlatformOnLeave platform_on_leave = PLATFORM_ON_LEAVE_ADD_VELOCITY;

	bool floor_constant_speed = false;
	bool floor_stop_on_slope = true;
	bool floor_block_on_wall = true;
	bool slide_on_ceiling = true;
	int max_slides = 4;
	int platform_layer = 0;
	real_t floor_max_angle = Math::deg_to_rad((real_t)45.0);
	real_t floor_snap_length = 1;
	real_t wall_min_slide_angle = Math::deg_to_rad((real_t)15.0);
	Vector2 up_direction = Vector2(0.0, -1.0);
	uint32_t platform_floor_layers = UINT32_MAX;
	uint32_t platform_wall_layers = 0;
	Vector2 velocity;

	Vector2 floor_normal;
	Vector2 platform_velocity;
	Vector2 wall_normal;
	Vector2 last_motion;
	Vector2 previous_position;
	Vector2 real_velocity;

	RID platform_rid;
	ObjectID platform_object_id;
	bool on_floor = false;
	bool on_ceiling = false;
	bool on_wall = false;

	Vector<PS2DT::MotionResult> motion_results;
	Vector<Ref<KinematicCollision2D>> slide_colliders;

	void _move_and_slide_floating(double in_delta_arg);
	void _move_and_slide_grounded(double in_delta_arg, bool in_was_on_floor);

	Ref<KinematicCollision2D> _get_slide_collision(int in_bounce);
	Ref<KinematicCollision2D> _get_last_slide_collision();
	const Vector2 &get_up_direction() const;
	bool _on_floor_if_snapped(bool in_was_on_floor, bool in_vel_dir_facing_up);
	void set_up_direction(const Vector2 &in_up_direction);
	void _set_collision_direction(const PS2DT::MotionResult &in_result);
	void _set_platform_data(const PS2DT::MotionResult &in_result);
	void _apply_floor_snap(bool in_wall_as_floor = false);
	void _snap_on_floor(bool in_was_on_floor, bool in_vel_dir_facing_up, bool in_wall_as_floor = false);

protected:
	void _notification(int in_what);
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;
};

DECLARE_VARIANT_ENUM(CharacterBody2D::MotionMode);
DECLARE_VARIANT_ENUM(CharacterBody2D::PlatformOnLeave);

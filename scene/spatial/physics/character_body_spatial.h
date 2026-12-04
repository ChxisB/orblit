/**************************************************************************/
/*  character_body_spatial.h                                              */

#pragma once

#include "scene/spatial/physics/kinematic_collision_spatial.h"
#include "scene/spatial/physics/physics_body_spatial.h"

// A body that game code moves by velocity. It slides along what it hits.
class CharacterBody3D : public PhysicsBody3D {
	ORBLIT_CLASS(CharacterBody3D, PhysicsBody3D);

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

	CharacterBody3D();

	bool move_and_slide();
	void apply_floor_snap();

	bool is_on_floor() const { return collision_state.floor; }
	bool is_on_wall() const { return collision_state.wall; }
	bool is_on_ceiling() const { return collision_state.ceiling; }
	bool is_on_floor_only() const { return collision_state.is_only(true, false, false); }
	bool is_on_wall_only() const { return collision_state.is_only(false, true, false); }
	bool is_on_ceiling_only() const { return collision_state.is_only(false, false, true); }

	const Vector3 &get_floor_normal() const { return floor_normal; }
	const Vector3 &get_wall_normal() const { return wall_normal; }
	real_t get_floor_angle(const Vector3 &in_up_direction = Vector3(0.0, 1.0, 0.0)) const;
	const Vector3 &get_platform_velocity() const { return platform_velocity; }
	const Vector3 &get_platform_angular_velocity() const { return platform_angular_velocity; }

	int get_slide_collision_count() const { return motion_results.size(); }
	PS3DT::MotionResult get_slide_collision(int in_bounce) const;

	const Vector3 &get_velocity() const { return velocity; }
	void set_velocity(const Vector3 &in_velocity) { velocity = in_velocity; }
	const Vector3 &get_real_velocity() const { return real_velocity; }
	const Vector3 &get_last_motion() const { return last_motion; }
	Vector3 get_position_delta() const { return get_global_transform().origin - previous_position; }
	virtual Vector3 get_linear_velocity() const override { return real_velocity; }

	MotionMode get_motion_mode() const { return motion_mode; }
	void set_motion_mode(MotionMode in_mode) { motion_mode = in_mode; }
	int get_max_slides() const { return max_slides; }
	void set_max_slides(int in_max_slides);
	real_t get_safe_margin() const { return margin; }
	void set_safe_margin(real_t in_margin) { margin = in_margin; }
	real_t get_wall_min_slide_angle() const { return wall_min_slide_angle; }
	void set_wall_min_slide_angle(real_t in_radians) { wall_min_slide_angle = in_radians; }
	bool is_slide_on_ceiling_enabled() const { return slide_on_ceiling; }
	void set_slide_on_ceiling_enabled(bool in_enabled) { slide_on_ceiling = in_enabled; }

	real_t get_floor_max_angle() const { return floor_max_angle; }
	void set_floor_max_angle(real_t in_radians) { floor_max_angle = in_radians; }
	real_t get_floor_snap_length() { return floor_snap_length; }
	void set_floor_snap_length(real_t in_floor_snap_length);
	bool is_floor_stop_on_slope_enabled() const { return floor_stop_on_slope; }
	void set_floor_stop_on_slope_enabled(bool in_enabled) { floor_stop_on_slope = in_enabled; }
	bool is_floor_constant_speed_enabled() const { return floor_constant_speed; }
	void set_floor_constant_speed_enabled(bool in_enabled) { floor_constant_speed = in_enabled; }
	bool is_floor_block_on_wall_enabled() const { return floor_block_on_wall; }
	void set_floor_block_on_wall_enabled(bool in_enabled) { floor_block_on_wall = in_enabled; }

	PlatformOnLeave get_platform_on_leave() const { return platform_on_leave; }
	void set_platform_on_leave(PlatformOnLeave in_on_leave) { platform_on_leave = in_on_leave; }
	uint32_t get_platform_floor_layers() const { return platform_floor_layers; }
	void set_platform_floor_layers(uint32_t in_layers) { platform_floor_layers = in_layers; }
	uint32_t get_platform_wall_layers() const { return platform_wall_layers; }
	void set_platform_wall_layers(uint32_t in_layers) { platform_wall_layers = in_layers; }

protected:
	void _notification(int in_what);
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

private:
	struct GroundedSlide;

	// Which sides of the body touch something.
	struct CollisionState {
		bool floor = false;
		bool wall = false;
		bool ceiling = false;

		bool is_only(bool in_floor, bool in_wall, bool in_ceiling) const {
			return floor == in_floor && wall == in_wall && ceiling == in_ceiling;
		}
	};

	// How far past floor_max_angle a surface may lean. A 45 degree slope must
	// still count as floor at a limit of 45 degrees despite rounding.
	static constexpr double FLOOR_ANGLE_THRESHOLD = 0.01;

	MotionMode motion_mode = MOTION_MODE_GROUNDED;
	PlatformOnLeave platform_on_leave = PLATFORM_ON_LEAVE_ADD_VELOCITY;
	real_t margin = 0.001;
	int max_slides = 6;
	bool floor_constant_speed = false;
	bool floor_stop_on_slope = true;
	bool floor_block_on_wall = true;
	bool slide_on_ceiling = true;
	real_t floor_snap_length = 0.1;
	real_t floor_max_angle = Math::deg_to_rad((real_t)45.0);
	real_t wall_min_slide_angle = Math::deg_to_rad((real_t)15.0);
	uint32_t platform_floor_layers = UINT32_MAX;
	uint32_t platform_wall_layers = 0;
	Vector3 up_direction = Vector3(0.0, 1.0, 0.0);
	Vector3 velocity;

	// What the last move found.
	CollisionState collision_state;
	Vector3 floor_normal;
	Vector3 wall_normal;
	Vector3 ceiling_normal;
	Vector3 last_motion;
	Vector3 previous_position;
	Vector3 real_velocity;
	RID platform_rid;
	ObjectID platform_object_id;
	uint32_t platform_layer = 0;
	Vector3 platform_velocity;
	Vector3 platform_angular_velocity;
	Vector3 platform_ceiling_velocity;
	Vector<PS3DT::MotionResult> motion_results;
	Vector<Ref<KinematicCollision3D>> slide_colliders;

	const Vector3 &get_up_direction() const { return up_direction; }
	void set_up_direction(const Vector3 &in_up_direction);
	Ref<KinematicCollision3D> _get_slide_collision(int in_bounce);
	Ref<KinematicCollision3D> _get_last_slide_collision();

	static void _bind_settings();
	static void _bind_state_queries();
	static void _add_settings_properties();

	void _refresh_platform_velocity(Vector3 &r_velocity);
	void _move_with_platform(const Vector3 &in_motion);
	void _keep_platform_velocity(Vector3 in_platform_velocity);
	void _move_and_slide_floating(double in_delta);
	bool _floating_slide(const PS3DT::MotionResult &in_result, bool in_first_slide, Vector3 &r_motion);
	void _move_and_slide_grounded(double in_delta, bool in_was_on_floor);

	PS3DT::MotionParameters _floor_probe() const;
	bool _on_floor_if_snapped(bool in_was_on_floor, bool in_rising);
	void _snap_on_floor(bool in_was_on_floor, bool in_rising);

	bool _is_floor_angle(real_t in_angle) const { return in_angle <= floor_max_angle + FLOOR_ANGLE_THRESHOLD; }
	void _set_collision_direction(const PS3DT::MotionResult &in_result, CollisionState &r_found, CollisionState in_apply = { true, true, true });
	bool _take_floor_or_ceiling(const PS3DT::MotionCollision &in_collision, CollisionState in_apply, CollisionState &r_found, real_t &r_floor_depth);
	void _take_wall(const PS3DT::MotionCollision &in_collision);
	void _set_platform_data(const PS3DT::MotionCollision &in_collision);
};

DECLARE_VARIANT_ENUM(CharacterBody3D::MotionMode);
DECLARE_VARIANT_ENUM(CharacterBody3D::PlatformOnLeave);

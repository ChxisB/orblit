/**************************************************************************/
/*  vehicle_body_spatial.h                                                     */

#pragma once

#include "scene/spatial/physics/rigid_body_spatial.h"

class VehicleBody3D;

// A sprung ray that carries part of a VehicleBody3D. It is not a physics body itself.
class VehicleWheel3D : public Entity3D {
	ORBLIT_CLASS(VehicleWheel3D, Entity3D);

	friend class VehicleBody3D;

	struct Contact {
		Vector3 ray_start;
		Vector3 down;
		Vector3 axle;
		Vector3 point;
		Vector3 normal;
		real_t suspension_length = 0.0;
		PhysicsBody3D *ground = nullptr;
		bool touching = false;
	} contact;

	struct Pose {
		Vector3 up;
		Vector3 right;
		Vector3 origin;
		real_t steering = 0;
	};

	// The pose of the last two physics steps, so that frames in between can blend them.
	class Interpolation {
		Pose previous;
		Pose current;
		real_t angle = 0;
		real_t angle_delta = 0;
		bool started = false;
		bool snap_queued = false;

	public:
		void step(const Pose &p_pose);
		void rotate(real_t p_delta);
		void pump();
		void queue_snap() { snap_queued = true; }
		// False before the first physics step, when there is nothing to draw.
		[[nodiscard]] bool blend(real_t p_fraction, Transform3D &r_transform) const;
	} interpolation;

	Transform3D world_transform;
	// Where the wheel was placed under the chassis, in chassis space.
	Vector3 mount_point;
	Vector3 mount_down;
	Vector3 mount_axle;

	real_t radius = 0.5;
	real_t rest_length = 0.15;
	real_t travel = 0.2;
	real_t stiffness = 5.88;
	real_t compression_damping = 0.83;
	real_t relaxation_damping = 0.88;
	real_t max_suspension_force = 6000.0;
	real_t friction_slip = 10.5;
	real_t roll_influence = 0.1;
	bool traction = false;
	bool steers = false;

	real_t engine_force = 0.0;
	real_t brake = 0.0;
	real_t steering = 0.0;

	// Results of the last physics step.
	real_t spin_angle = 0.0;
	real_t spin_delta = 0.0;
	real_t rpm = 0.0;
	real_t skid = 0.0;
	real_t suspension_force = 0.0;
	real_t suspension_velocity = 0.0;
	real_t inverse_contact_dot = 1.0;

	void _attach(VehicleBody3D *p_body);
	void _aim(const Transform3D &p_chassis);
	void _place(const Transform3D &p_chassis, bool p_interpolated);
	void _roll(PhysicsDirectBodyState3D *p_state, bool p_interpolated);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_radius(real_t p_radius);
	real_t get_radius() const { return radius; }

	void set_suspension_rest_length(real_t p_length);
	real_t get_suspension_rest_length() const { return rest_length; }

	void set_suspension_travel(real_t p_length) { travel = p_length; }
	real_t get_suspension_travel() const { return travel; }

	void set_suspension_stiffness(real_t p_stiffness) { stiffness = p_stiffness; }
	real_t get_suspension_stiffness() const { return stiffness; }

	void set_suspension_max_force(real_t p_force) { max_suspension_force = p_force; }
	real_t get_suspension_max_force() const { return max_suspension_force; }

	void set_damping_compression(real_t p_damping) { compression_damping = p_damping; }
	real_t get_damping_compression() const { return compression_damping; }

	void set_damping_relaxation(real_t p_damping) { relaxation_damping = p_damping; }
	real_t get_damping_relaxation() const { return relaxation_damping; }

	void set_friction_slip(real_t p_slip) { friction_slip = p_slip; }
	real_t get_friction_slip() const { return friction_slip; }

	void set_roll_influence(real_t p_influence) { roll_influence = p_influence; }
	real_t get_roll_influence() const { return roll_influence; }

	void set_use_as_traction(bool p_enable) { traction = p_enable; }
	bool is_used_as_traction() const { return traction; }

	void set_use_as_steering(bool p_enable) { steers = p_enable; }
	bool is_used_as_steering() const { return steers; }

	void set_engine_force(real_t p_force) { engine_force = p_force; }
	real_t get_engine_force() const { return engine_force; }

	void set_brake(real_t p_brake) { brake = p_brake; }
	real_t get_brake() const { return brake; }

	void set_steering(real_t p_angle) { steering = p_angle; }
	real_t get_steering() const { return steering; }

	bool is_in_contact() const { return contact.touching; }
	Vector3 get_contact_point() const { return contact.point; }
	Vector3 get_contact_normal() const { return contact.normal; }
	Entity3D *get_contact_body() const { return contact.ground; }

	real_t get_skidinfo() const { return skid; }
	real_t get_rpm() const { return rpm; }

	PackedStringArray get_configuration_warnings() const override;

	VehicleWheel3D();
};

// A rigid body driven by ray wheels instead of wheel colliders.
class VehicleBody3D : public RigidBody3D {
	ORBLIT_CLASS(VehicleBody3D, RigidBody3D);

	friend class VehicleWheel3D;

	Vector<VehicleWheel3D *> wheels;
	HashSet<RID> exclude;

	real_t engine_force = 0.0;
	real_t brake = 0.0;
	real_t steering = 0.0;

	void _cast_wheel(VehicleWheel3D &p_wheel, PhysicsDirectBodyState3D *p_state);
	void _apply_suspension(PhysicsDirectBodyState3D *p_state);
	void _apply_friction(PhysicsDirectBodyState3D *p_state);
	static real_t _side_impulse(PhysicsDirectBodyState3D *p_state, const VehicleWheel3D &p_wheel, const Vector3 &p_axle, real_t p_chassis_mass);
	static real_t _drive_impulse(PhysicsDirectBodyState3D *p_state, const VehicleWheel3D &p_wheel, const Vector3 &p_forward);

	void _update_process_mode();
	void _blend_wheels();

	void _body_state_changed(PhysicsDirectBodyState3D *p_state) override;

protected:
	void _notification(int in_what);
	static void register_members();

	void _physics_interpolated_changed() override;
	void fti_pump_xform() override;

public:
	void set_engine_force(real_t p_force);
	real_t get_engine_force() const { return engine_force; }

	void set_brake(real_t p_brake);
	real_t get_brake() const { return brake; }

	void set_steering(real_t p_angle);
	real_t get_steering() const { return steering; }

	VehicleBody3D();
};

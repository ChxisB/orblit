/**************************************************************************/
/*  vehicle_body_spatial.h                                                     */

#pragma once

#include "scene/spatial/physics/physics_body_spatial.h"
#include "scene/spatial/physics/rigid_body_spatial.h"

class VehicleBody3D;

class VehicleWheel3D : public Entity3D {
	ORBLIT_CLASS(VehicleWheel3D, Entity3D);

	friend class VehicleBody3D;

	struct WheelXform {
		Vector3 up;
		Vector3 right;
		Vector3 origin;
		real_t steering = 0;
	};

	class FTIData {
		real_t curr_rotation = 0;
		real_t curr_rotation_delta = 0;

	public:
		WheelXform curr;
		WheelXform prev;

		// If a wheel is added on a frame, the xform will not be set until it has been physics updated at least once.
		bool unset = true;
		bool reset_queued = false;

		void rotate(real_t in_delta_arg) {
			curr_rotation += in_delta_arg;
			curr_rotation_delta = in_delta_arg;

			// Wrap rotation to prevent float error.
			double wrapped = Math::fmod(curr_rotation + Math::PI, Math::TAU);
			if (wrapped < 0) {
				wrapped += Math::TAU;
			}
			curr_rotation = wrapped - Math::PI;
		}

		void pump() {
			prev = curr;
			curr_rotation_delta = 0;
		}
		void update_world_xform(Transform3D &out_xform, real_t in_interpolation_fraction);
	} fti_data;

	Transform3D m_worldTransform;
	Transform3D local_xform;
	bool engine_traction = false;
	bool steers = false;

	Vector3 m_chassisConnectionPointCS; //const
	Vector3 m_wheelDirectionCS; //const
	Vector3 m_wheelAxleCS; // const or modified by steering

	real_t m_suspensionRestLength = 0.15;
	real_t m_maxSuspensionTravel = 0.2;
	real_t m_wheelRadius = 0.5;

	real_t m_suspensionStiffness = 5.88;
	real_t m_wheelsDampingCompression = 0.83;
	real_t m_wheelsDampingRelaxation = 0.88;
	real_t m_frictionSlip = 10.5;
	real_t m_maxSuspensionForce = 6000.0;
	bool m_bIsFrontWheel = false;

	VehicleBody3D *body = nullptr;

	//btVector3	m_wheelAxleCS; // const or modified by steering ?

	real_t m_steering = 0.0;
	real_t m_rotation = 0.0;
	real_t m_deltaRotation = 0.0;
	real_t m_rpm = 0.0;
	real_t m_rollInfluence = 0.1;
	real_t m_engineForce = 0.0;
	real_t m_brake = 0.0;

	real_t m_clippedInvContactDotSuspension = 1.0;
	real_t m_suspensionRelativeVelocity = 0.0;
	//calculated by suspension
	real_t m_wheelsSuspensionForce = 0.0;
	real_t m_skidInfo = 0.0;

	struct RaycastInfo {
		//set by raycaster
		Vector3 m_contactNormalWS; //contactnormal
		Vector3 m_contactPointWS; //raycast hitpoint
		real_t m_suspensionLength = 0.0;
		Vector3 m_hardPointWS; //raycast starting point
		Vector3 m_wheelDirectionWS; //direction in worldspace
		Vector3 m_wheelAxleWS; // axle in worldspace
		bool m_isInContact = false;
		PhysicsBody3D *m_groundObject = nullptr; //could be general void* ptr
	} m_raycastInfo;

	void _update(PhysicsDirectBodyState3D *s);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_radius(real_t in_radius);
	real_t get_radius() const;

	void set_suspension_rest_length(real_t in_length_arg);
	real_t get_suspension_rest_length() const;

	void set_suspension_travel(real_t in_length_arg);
	real_t get_suspension_travel() const;

	void set_suspension_stiffness(real_t in_value);
	real_t get_suspension_stiffness() const;

	void set_suspension_max_force(real_t in_value);
	real_t get_suspension_max_force() const;

	void set_damping_compression(real_t in_value);
	real_t get_damping_compression() const;

	void set_damping_relaxation(real_t in_value);
	real_t get_damping_relaxation() const;

	void set_friction_slip(real_t in_value);
	real_t get_friction_slip() const;

	void set_use_as_traction(bool in_enable);
	bool is_used_as_traction() const;

	void set_use_as_steering(bool in_enabled);
	bool is_used_as_steering() const;

	bool is_in_contact() const;

	Vector3 get_contact_point() const;

	Vector3 get_contact_normal() const;

	Entity3D *get_contact_body() const;

	void set_roll_influence(real_t in_value);
	real_t get_roll_influence() const;

	real_t get_skidinfo() const;

	real_t get_rpm() const;

	void set_engine_force(real_t in_engine_force);
	real_t get_engine_force() const;

	void set_brake(real_t in_brake);
	real_t get_brake() const;

	void set_steering(real_t in_steering);
	real_t get_steering() const;

	PackedStringArray get_configuration_warnings() const override;

	VehicleWheel3D();
};

class VehicleBody3D : public RigidBody3D {
	ORBLIT_CLASS(VehicleBody3D, RigidBody3D);

	real_t engine_force = 0.0;
	real_t brake = 0.0;

	real_t m_pitchControl = 0.0;
	real_t m_steeringValue = 0.0;
	real_t m_currentVehicleSpeedKmHour = 0.0;

	HashSet<RID> exclude;

	Vector<Vector3> m_forwardWS;
	Vector<Vector3> m_axle;
	Vector<real_t> m_forwardImpulse;
	Vector<real_t> m_sideImpulse;

	struct btVehicleWheelContactPoint {
		PhysicsDirectBodyState3D *m_s = nullptr;
		PhysicsBody3D *m_body1 = nullptr;
		Vector3 m_frictionPositionWorld;
		Vector3 m_frictionDirectionWorld;
		real_t m_jacDiagABInv = 0.0;
		real_t m_maxImpulse = 0.0;

		btVehicleWheelContactPoint(PhysicsDirectBodyState3D *s, PhysicsBody3D *body1, const Vector3 &frictionPosWorld, const Vector3 &frictionDirectionWorld, real_t maxImpulse);
	};

	void _resolve_single_bilateral(PhysicsDirectBodyState3D *s, const Vector3 &pos1, PhysicsBody3D *body2, const Vector3 &pos2, const Vector3 &normal, real_t &impulse, const real_t in_rollInfluence);
	real_t _calc_rolling_friction(btVehicleWheelContactPoint &contactPoint);

	void _update_friction(PhysicsDirectBodyState3D *s);
	void _update_suspension(PhysicsDirectBodyState3D *s);
	real_t _ray_cast(int in_idx_arg, PhysicsDirectBodyState3D *s);
	void _update_wheel_transform(VehicleWheel3D &wheel, PhysicsDirectBodyState3D *s);
	void _update_wheel(int in_idx_arg, PhysicsDirectBodyState3D *s);

	void _update_process_mode();

	friend class VehicleWheel3D;
	Vector<VehicleWheel3D *> wheels;

	static void register_members();

	static void _body_state_changed_callback(void *in_instance, PhysicsDirectBodyState3D *in_state_arg);
	virtual void _body_state_changed(PhysicsDirectBodyState3D *in_state_arg) override;

protected:
	void _notification(int in_what);

	virtual void _physics_interpolated_changed() override;
	virtual void fti_pump_xform() override;

public:
	void set_engine_force(real_t in_engine_force);
	real_t get_engine_force() const;

	void set_brake(real_t in_brake);
	real_t get_brake() const;

	void set_steering(real_t in_steering);
	real_t get_steering() const;

	VehicleBody3D();
};

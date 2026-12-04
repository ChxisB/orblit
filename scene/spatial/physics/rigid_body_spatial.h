/**************************************************************************/
/*  rigid_body_spatial.h                                                       */

#pragma once

#include "core/containers/vset.h"
#include "scene/spatial/physics/physics_body_spatial.h"

class PhysicsMaterial;

class RigidBody3D : public PhysicsBody3D {
	ORBLIT_CLASS(RigidBody3D, PhysicsBody3D);

public:
	enum FreezeMode {
		FREEZE_MODE_STATIC,
		FREEZE_MODE_KINEMATIC,
	};

	enum CenterOfMassMode {
		CENTER_OF_MASS_MODE_AUTO,
		CENTER_OF_MASS_MODE_CUSTOM,
	};

	enum DampMode {
		DAMP_MODE_COMBINE,
		DAMP_MODE_REPLACE,
	};

private:
	bool can_sleep = true;
	bool lock_rotation = false;
	bool freeze = false;
	FreezeMode freeze_mode = FREEZE_MODE_STATIC;

	real_t mass = 1.0;
	Vector3 inertia;
	CenterOfMassMode center_of_mass_mode = CENTER_OF_MASS_MODE_AUTO;
	Vector3 center_of_mass;

	Ref<PhysicsMaterial> physics_material_override;

	Vector3 linear_velocity;
	Vector3 angular_velocity;
	Basis inverse_inertia_tensor;
	real_t gravity_scale = 1.0;

	DampMode linear_damp_mode = DAMP_MODE_COMBINE;
	DampMode angular_damp_mode = DAMP_MODE_COMBINE;

	real_t linear_damp = 0.0;
	real_t angular_damp = 0.0;

	bool sleeping = false;
	bool ccd = false;

	int max_contacts_reported = 0;
	int contact_count = 0;

	bool custom_integrator = false;

	struct ShapePair {
		int body_shape = 0;
		int local_shape = 0;
		bool tagged = false;
		bool operator<(const ShapePair &in_sp) const {
			if (body_shape == in_sp.body_shape) {
				return local_shape < in_sp.local_shape;
			} else {
				return body_shape < in_sp.body_shape;
			}
		}

		ShapePair() {}
		ShapePair(int in_bs, int in_ls) {
			body_shape = in_bs;
			local_shape = in_ls;
			tagged = false;
		}
	};
	struct RigidBody3D_RemoveAction {
		RID rid;
		ObjectID body_id;
		ShapePair pair;
	};
	struct BodyState {
		RID rid;
		//int rc;
		bool in_tree = false;
		VSet<ShapePair> shapes;
	};

	struct ContactMonitor {
		bool locked = false;
		HashMap<ObjectID, BodyState> body_map;
	};

	ContactMonitor *contact_monitor = nullptr;
	void _body_enter_tree(ObjectID in_id_arg);
	void _body_exit_tree(ObjectID in_id_arg);

	void _body_inout(int in_status, const RID &in_body, ObjectID in_instance, int in_body_shape, int in_local_shape);
	static void _body_state_changed_callback(void *in_instance, PhysicsDirectBodyState3D *in_state_arg);

	void _sync_body_state(PhysicsDirectBodyState3D *in_state_arg);

protected:
	void _notification(int in_what);
	static void register_members();

	void _validate_property(PropertyInfo &in_property) const;

	ORBLIT_VIRTUAL1(_integrate_forces, RequiredParam<PhysicsDirectBodyState3D>)

	virtual void _body_state_changed(PhysicsDirectBodyState3D *in_state_arg);

	void _apply_body_mode();

public:
	void set_lock_rotation_enabled(bool in_lock_rotation);
	bool is_lock_rotation_enabled() const;

	void set_freeze_enabled(bool in_freeze);
	bool is_freeze_enabled() const;

	void set_freeze_mode(FreezeMode in_freeze_mode);
	FreezeMode get_freeze_mode() const;

	void set_mass(real_t in_mass);
	real_t get_mass() const;

	virtual real_t get_inverse_mass() const override { return 1.0 / mass; }

	void set_inertia(const Vector3 &in_inertia);
	const Vector3 &get_inertia() const;

	void set_center_of_mass_mode(CenterOfMassMode in_mode);
	CenterOfMassMode get_center_of_mass_mode() const;

	void set_center_of_mass(const Vector3 &in_center_of_mass);
	const Vector3 &get_center_of_mass() const;

	void set_physics_material_override(const Ref<PhysicsMaterial> &in_physics_material_override);
	Ref<PhysicsMaterial> get_physics_material_override() const;

	void set_linear_velocity(const Vector3 &in_velocity);
	Vector3 get_linear_velocity() const override;

	_FORCE_INLINE_ Vector3 get_velocity_at_local_position(const Vector3 &in_position) const {
		return linear_velocity + angular_velocity.cross(in_position + get_global_position() - to_global(center_of_mass));
	}

	_FORCE_INLINE_ Vector3 get_velocity_at_position(const Vector3 &in_position) const {
		return linear_velocity + angular_velocity.cross(in_position - to_global(center_of_mass));
	}

	void set_axis_velocity(const Vector3 &in_axis);

	void set_angular_velocity(const Vector3 &in_velocity);
	Vector3 get_angular_velocity() const override;

	Basis get_inverse_inertia_tensor() const;

	void set_gravity_scale(real_t in_gravity_scale);
	real_t get_gravity_scale() const;

	void set_linear_damp_mode(DampMode in_mode);
	DampMode get_linear_damp_mode() const;

	void set_angular_damp_mode(DampMode in_mode);
	DampMode get_angular_damp_mode() const;

	void set_linear_damp(real_t in_linear_damp);
	real_t get_linear_damp() const;

	void set_angular_damp(real_t in_angular_damp);
	real_t get_angular_damp() const;

	void set_use_custom_integrator(bool in_enable);
	bool is_using_custom_integrator();

	void set_sleeping(bool in_sleeping);
	bool is_sleeping() const;

	void set_can_sleep(bool in_active);
	bool is_able_to_sleep() const;

	void set_contact_monitor(bool in_enabled);
	bool is_contact_monitor_enabled() const;

	void set_max_contacts_reported(int in_amount);
	int get_max_contacts_reported() const;
	int get_contact_count() const;

	void set_use_continuous_collision_detection(bool in_enable);
	bool is_using_continuous_collision_detection() const;

	TypedArray<Entity3D> get_colliding_bodies() const;

	void apply_central_impulse(const Vector3 &in_impulse);
	void apply_impulse(const Vector3 &in_impulse, const Vector3 &in_position = Vector3());
	void apply_torque_impulse(const Vector3 &in_impulse);

	void apply_central_force(const Vector3 &in_force);
	void apply_force(const Vector3 &in_force, const Vector3 &in_position = Vector3());
	void apply_torque(const Vector3 &in_torque);

	void add_constant_central_force(const Vector3 &in_force);
	void add_constant_force(const Vector3 &in_force, const Vector3 &in_position = Vector3());
	void add_constant_torque(const Vector3 &in_torque);

	void set_constant_force(const Vector3 &in_force);
	Vector3 get_constant_force() const;

	void set_constant_torque(const Vector3 &in_torque);
	Vector3 get_constant_torque() const;

	virtual PackedStringArray get_configuration_warnings() const override;

	RigidBody3D();
	~RigidBody3D();

private:
	void _reload_physics_characteristics();
};

DECLARE_VARIANT_ENUM(RigidBody3D::FreezeMode);
DECLARE_VARIANT_ENUM(RigidBody3D::CenterOfMassMode);
DECLARE_VARIANT_ENUM(RigidBody3D::DampMode);

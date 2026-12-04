/**************************************************************************/
/*  rigid_body_planar.h                                                       */

#pragma once

#include "core/containers/vset.h"
#include "scene/planar/physics/physics_body_planar.h"
#include "systems/physics_planar/direct_states/physics_direct_body_state_planar.h"

class PhysicsMaterial;

class RigidBody2D : public PhysicsBody2D {
	ORBLIT_CLASS(RigidBody2D, PhysicsBody2D);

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

	enum CCDMode {
		CCD_MODE_DISABLED,
		CCD_MODE_CAST_RAY,
		CCD_MODE_CAST_SHAPE,
	};

private:
	bool can_sleep = true;
	bool lock_rotation = false;
	bool freeze = false;
	FreezeMode freeze_mode = FREEZE_MODE_STATIC;

	real_t mass = 1.0;
	real_t inertia = 0.0;
	CenterOfMassMode center_of_mass_mode = CENTER_OF_MASS_MODE_AUTO;
	Vector2 center_of_mass;

	Ref<PhysicsMaterial> physics_material_override;
	real_t gravity_scale = 1.0;

	DampMode linear_damp_mode = DAMP_MODE_COMBINE;
	DampMode angular_damp_mode = DAMP_MODE_COMBINE;

	real_t linear_damp = 0.0;
	real_t angular_damp = 0.0;

	Vector2 linear_velocity;
	real_t angular_velocity = 0.0;
	bool sleeping = false;

	int max_contacts_reported = 0;
	int contact_count = 0;

	bool custom_integrator = false;

	CCDMode ccd_mode = CCD_MODE_DISABLED;

	struct ShapePair {
		int body_shape = 0;
		int local_shape = 0;
		bool tagged = false;
		bool operator<(const ShapePair &in_sp) const {
			if (body_shape == in_sp.body_shape) {
				return local_shape < in_sp.local_shape;
			}

			return body_shape < in_sp.body_shape;
		}

		ShapePair() {}
		ShapePair(int in_bs, int in_ls) {
			body_shape = in_bs;
			local_shape = in_ls;
		}
	};
	struct RigidBody2D_RemoveAction {
		RID rid;
		ObjectID body_id;
		ShapePair pair;
	};
	struct BodyState {
		RID rid;
		//int rc;
		bool in_scene = false;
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

	static void _body_state_changed_callback(void *in_instance, PhysicsDirectBodyState2D *in_state_arg);
	void _body_state_changed(PhysicsDirectBodyState2D *in_state_arg);

	void _sync_body_state(PhysicsDirectBodyState2D *in_state_arg);

protected:
	void _notification(int in_what);
	static void register_members();

	void _validate_property(PropertyInfo &in_property) const;

	ORBLIT_VIRTUAL1(_integrate_forces, RequiredParam<PhysicsDirectBodyState2D>)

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

	void set_inertia(real_t in_inertia);
	real_t get_inertia() const;

	void set_center_of_mass_mode(CenterOfMassMode in_mode);
	CenterOfMassMode get_center_of_mass_mode() const;

	void set_center_of_mass(const Vector2 &in_center_of_mass);
	const Vector2 &get_center_of_mass() const;

	void set_physics_material_override(const Ref<PhysicsMaterial> &in_physics_material_override);
	Ref<PhysicsMaterial> get_physics_material_override() const;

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

	void set_linear_velocity(const Vector2 &in_velocity);
	Vector2 get_linear_velocity() const;

	_FORCE_INLINE_ Vector2 get_velocity_at_local_position(const Vector2 &in_position) const {
		const Vector2 com_to_pos = in_position + get_global_position() - to_global(center_of_mass);
		return linear_velocity + Vector2(-angular_velocity * com_to_pos.y, angular_velocity * com_to_pos.x);
	}

	_FORCE_INLINE_ Vector2 get_velocity_at_position(const Vector2 &in_position) const {
		const Vector2 com_to_pos = in_position - to_global(center_of_mass);
		return linear_velocity + Vector2(-angular_velocity * com_to_pos.y, angular_velocity * com_to_pos.x);
	}

	void set_axis_velocity(const Vector2 &in_axis);

	void set_angular_velocity(real_t in_velocity);
	real_t get_angular_velocity() const;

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

	void set_continuous_collision_detection_mode(CCDMode in_mode);
	CCDMode get_continuous_collision_detection_mode() const;

	void apply_central_impulse(const Vector2 &in_impulse);
	void apply_impulse(const Vector2 &in_impulse, const Vector2 &in_position = Vector2());
	void apply_torque_impulse(real_t in_torque);

	void apply_central_force(const Vector2 &in_force);
	void apply_force(const Vector2 &in_force, const Vector2 &in_position = Vector2());
	void apply_torque(real_t in_torque);

	void add_constant_central_force(const Vector2 &in_force);
	void add_constant_force(const Vector2 &in_force, const Vector2 &in_position = Vector2());
	void add_constant_torque(real_t in_torque);

	void set_constant_force(const Vector2 &in_force);
	Vector2 get_constant_force() const;

	void set_constant_torque(real_t in_torque);
	real_t get_constant_torque() const;

	TypedArray<Entity2D> get_colliding_bodies() const; //function for script

	virtual PackedStringArray get_configuration_warnings() const override;

	RigidBody2D();
	~RigidBody2D();

private:
	void _reload_physics_characteristics();
};

DECLARE_VARIANT_ENUM(RigidBody2D::FreezeMode);
DECLARE_VARIANT_ENUM(RigidBody2D::CenterOfMassMode);
DECLARE_VARIANT_ENUM(RigidBody2D::DampMode);
DECLARE_VARIANT_ENUM(RigidBody2D::CCDMode);

/**************************************************************************/
/*  body_spatial.h                                                             */

#pragma once

#include "area_spatial.h"
#include "collision_object_spatial.h"

#include "core/containers/vset.h"
#include "systems/physics_spatial/physics_system_spatial_constants.h"

class OrblitConstraint3D;
class OrblitPhysicsDirectBodyState3D;

class OrblitBody3D : public OrblitCollisionObject3D {
	PS3DE::BodyMode mode = PS3DE::BODY_MODE_RIGID;

	Vector3 linear_velocity;
	Vector3 angular_velocity;

	Vector3 prev_linear_velocity;
	Vector3 prev_angular_velocity;

	Vector3 constant_linear_velocity;
	Vector3 constant_angular_velocity;

	Vector3 biased_linear_velocity;
	Vector3 biased_angular_velocity;
	real_t mass = 1.0;
	real_t bounce = 0.0;
	real_t friction = 1.0;
	Vector3 inertia;

	PS3DE::BodyDampMode linear_damp_mode = PS3DE::BODY_DAMP_MODE_COMBINE;
	PS3DE::BodyDampMode angular_damp_mode = PS3DE::BODY_DAMP_MODE_COMBINE;

	real_t linear_damp = 0.0;
	real_t angular_damp = 0.0;

	real_t total_linear_damp = 0.0;
	real_t total_angular_damp = 0.0;

	real_t gravity_scale = 1.0;

	uint16_t locked_axis = 0;

	real_t _inv_mass = 1.0;
	Vector3 _inv_inertia; // Relative to the principal axes of inertia

	// Relative to the local frame of reference
	Basis principal_inertia_axes_local;
	Vector3 center_of_mass_local;

	// In world orientation with local origin
	Basis _inv_inertia_tensor;
	Basis principal_inertia_axes;
	Vector3 center_of_mass;

	bool calculate_inertia = true;
	bool calculate_center_of_mass = true;

	Vector3 gravity;

	real_t still_time = 0.0;

	Vector3 applied_force;
	Vector3 applied_torque;

	Vector3 constant_force;
	Vector3 constant_torque;

	SelfList<OrblitBody3D> active_list;
	SelfList<OrblitBody3D> mass_properties_update_list;
	SelfList<OrblitBody3D> direct_state_query_list;

	VSet<RID> exceptions;
	bool omit_force_integration = false;
	bool active = true;

	bool continuous_cd = false;
	bool can_sleep = true;
	// Set by an explicit sleep request and cleared by any wake. Shape changes must not wake such a body.
	bool sleep_requested = false;
	bool first_time_kinematic = false;

	void _mass_properties_changed();
	virtual void _shapes_changed() override;
	Transform3D new_transform;

	// A flat list, because the step walks every active body's constraints each step.
	LocalVector<OrblitConstraint3D *> constraints;

	Vector<AreaCMP> areas;

	struct Contact {
		Vector3 local_pos;
		Vector3 local_normal;
		Vector3 local_velocity_at_pos;
		real_t depth = 0.0;
		int local_shape = 0;
		Vector3 collider_pos;
		int collider_shape = 0;
		ObjectID collider_instance_id;
		RID collider;
		Vector3 collider_velocity_at_pos;
		Vector3 impulse;
	};

	Vector<Contact> contacts; //no contacts by default
	int contact_count = 0;

	Callable body_state_callback;

	struct ForceIntegrationCallbackData {
		Callable callable;
		Variant udata;
	};

	ForceIntegrationCallbackData *fi_callback_data = nullptr;

	OrblitPhysicsDirectBodyState3D *direct_state = nullptr;

	uint64_t island_step = 0;
	uint32_t island_node = 0;
	// Scratch for island coloring: bit n is set once a constraint of colour n touches this body.
	uint64_t colour_mask = 0;

	void _update_transform_dependent();

	friend class OrblitPhysicsDirectBodyState3D; // i give up, too many functions to expose

public:
	void set_state_sync_callback(const Callable &in_callable);
	void set_force_integration_callback(const Callable &in_callable, const Variant &in_udata = Variant());

	OrblitPhysicsDirectBodyState3D *get_direct_state();

	_FORCE_INLINE_ void add_area(OrblitArea3D *in_area) {
		int index = areas.find(AreaCMP(in_area));
		if (index > -1) {
			areas.write[index].refCount += 1;
		} else {
			areas.ordered_insert(AreaCMP(in_area));
		}
	}

	_FORCE_INLINE_ void remove_area(OrblitArea3D *in_area) {
		int index = areas.find(AreaCMP(in_area));
		if (index > -1) {
			areas.write[index].refCount -= 1;
			if (areas[index].refCount < 1) {
				areas.remove_at(index);
			}
		}
	}

	_FORCE_INLINE_ void set_max_contacts_reported(int in_size_arg) {
		RETURN_IF_BAD_INDEX(in_size_arg, PS3DC::MAX_CONTACTS_REPORTED_3D_MAX);
		contacts.resize(in_size_arg);
		contact_count = 0;
		if (mode == PS3DE::BODY_MODE_KINEMATIC && in_size_arg) {
			set_active(true);
		}
	}
	_FORCE_INLINE_ int get_max_contacts_reported() const { return contacts.size(); }

	_FORCE_INLINE_ bool can_report_contacts() const { return !contacts.is_empty(); }
	_FORCE_INLINE_ void add_contact(const Vector3 &in_local_pos, const Vector3 &in_local_normal, real_t in_depth, int in_local_shape, const Vector3 &in_local_velocity_at_pos, const Vector3 &in_collider_pos, int in_collider_shape, ObjectID in_collider_instance_id, const RID &in_collider, const Vector3 &in_collider_velocity_at_pos, const Vector3 &in_impulse);

	_FORCE_INLINE_ void add_exception(const RID &in_exception) { exceptions.insert(in_exception); }
	_FORCE_INLINE_ void remove_exception(const RID &in_exception) { exceptions.erase(in_exception); }
	_FORCE_INLINE_ bool has_exception(const RID &in_exception) const { return exceptions.has(in_exception); }
	_FORCE_INLINE_ const VSet<RID> &get_exceptions() const { return exceptions; }

	_FORCE_INLINE_ uint64_t get_island_step() const { return island_step; }
	_FORCE_INLINE_ void set_island_step(uint64_t in_step_arg) { island_step = in_step_arg; }
	_FORCE_INLINE_ uint32_t get_island_node() const { return island_node; }
	_FORCE_INLINE_ void set_island_node(uint32_t in_node_arg) { island_node = in_node_arg; }

	_FORCE_INLINE_ uint64_t get_colour_mask() const { return colour_mask; }
	_FORCE_INLINE_ void set_colour_mask(uint64_t in_mask_arg) { colour_mask = in_mask_arg; }

	_FORCE_INLINE_ void add_constraint(OrblitConstraint3D *in_constraint) { constraints.push_back(in_constraint); }
	// shortcut: removal scans the body's list, fine for tens of pairs; keep a slot index in the constraint if a body with thousands of pairs churns.
	_FORCE_INLINE_ void remove_constraint(OrblitConstraint3D *in_constraint) {
		const int64_t index = constraints.find(in_constraint);
		if (index >= 0) {
			constraints.remove_at_unordered(index);
		}
	}
	const LocalVector<OrblitConstraint3D *> &get_constraints() const { return constraints; }
	_FORCE_INLINE_ void clear_constraints() { constraints.clear(); }

	_FORCE_INLINE_ void set_omit_force_integration(bool in_omit_force_integration) { omit_force_integration = in_omit_force_integration; }
	_FORCE_INLINE_ bool get_omit_force_integration() const { return omit_force_integration; }

	_FORCE_INLINE_ Basis get_principal_inertia_axes() const { return principal_inertia_axes; }
	_FORCE_INLINE_ Vector3 get_center_of_mass() const { return center_of_mass; }
	_FORCE_INLINE_ Vector3 get_center_of_mass_local() const { return center_of_mass_local; }
	_FORCE_INLINE_ Vector3 xform_local_to_principal(const Vector3 &in_pos_arg) const { return principal_inertia_axes_local.xform(in_pos_arg - center_of_mass_local); }

	_FORCE_INLINE_ void set_linear_velocity(const Vector3 &in_velocity) { linear_velocity = in_velocity; }
	_FORCE_INLINE_ Vector3 get_linear_velocity() const { return linear_velocity; }

	_FORCE_INLINE_ void set_angular_velocity(const Vector3 &in_velocity) { angular_velocity = in_velocity; }
	_FORCE_INLINE_ Vector3 get_angular_velocity() const { return angular_velocity; }

	_FORCE_INLINE_ Vector3 get_prev_linear_velocity() const { return prev_linear_velocity; }
	_FORCE_INLINE_ Vector3 get_prev_angular_velocity() const { return prev_angular_velocity; }

	_FORCE_INLINE_ const Vector3 &get_biased_linear_velocity() const { return biased_linear_velocity; }
	_FORCE_INLINE_ const Vector3 &get_biased_angular_velocity() const { return biased_angular_velocity; }

	// The contact solver works on copies of the velocities and hands them back in one go.
	_FORCE_INLINE_ void set_solver_velocities(const Vector3 &in_linear, const Vector3 &in_angular, const Vector3 &in_biased_linear, const Vector3 &in_biased_angular) {
		linear_velocity = in_linear;
		angular_velocity = in_angular;
		biased_linear_velocity = in_biased_linear;
		biased_angular_velocity = in_biased_angular;
	}

	_FORCE_INLINE_ void apply_central_impulse(const Vector3 &in_impulse) {
		linear_velocity += in_impulse * _inv_mass;
	}

	_FORCE_INLINE_ void apply_impulse(const Vector3 &in_impulse, const Vector3 &in_position = Vector3()) {
		linear_velocity += in_impulse * _inv_mass;
		angular_velocity += _inv_inertia_tensor.xform((in_position - center_of_mass).cross(in_impulse));
	}

	_FORCE_INLINE_ void apply_torque_impulse(const Vector3 &in_impulse) {
		angular_velocity += _inv_inertia_tensor.xform(in_impulse);
	}

	_FORCE_INLINE_ void apply_bias_impulse(const Vector3 &in_impulse, const Vector3 &in_position = Vector3(), real_t in_max_delta_av = -1.0) {
		biased_linear_velocity += in_impulse * _inv_mass;
		if (in_max_delta_av != 0.0) {
			Vector3 delta_av = _inv_inertia_tensor.xform((in_position - center_of_mass).cross(in_impulse));
			if (in_max_delta_av > 0 && delta_av.length() > in_max_delta_av) {
				delta_av = delta_av.normalized() * in_max_delta_av;
			}
			biased_angular_velocity += delta_av;
		}
	}

	_FORCE_INLINE_ void apply_central_force(const Vector3 &in_force) {
		applied_force += in_force;
	}

	_FORCE_INLINE_ void apply_force(const Vector3 &in_force, const Vector3 &in_position = Vector3()) {
		applied_force += in_force;
		applied_torque += (in_position - center_of_mass).cross(in_force);
	}

	_FORCE_INLINE_ void apply_torque(const Vector3 &in_torque) {
		applied_torque += in_torque;
	}

	_FORCE_INLINE_ void add_constant_central_force(const Vector3 &in_force) {
		constant_force += in_force;
	}

	_FORCE_INLINE_ void add_constant_force(const Vector3 &in_force, const Vector3 &in_position = Vector3()) {
		constant_force += in_force;
		constant_torque += (in_position - center_of_mass).cross(in_force);
	}

	_FORCE_INLINE_ void add_constant_torque(const Vector3 &in_torque) {
		constant_torque += in_torque;
	}

	void set_constant_force(const Vector3 &in_force) { constant_force = in_force; }
	Vector3 get_constant_force() const { return constant_force; }

	void set_constant_torque(const Vector3 &in_torque) { constant_torque = in_torque; }
	Vector3 get_constant_torque() const { return constant_torque; }

	void set_active(bool in_active);
	_FORCE_INLINE_ bool is_active() const { return active; }

	_FORCE_INLINE_ void wakeup() {
		if ((!get_space()) || mode == PS3DE::BODY_MODE_STATIC || mode == PS3DE::BODY_MODE_KINEMATIC) {
			return;
		}
		set_active(true);
	}

	void set_param(PS3DE::BodyParameter in_param, const Variant &in_value);
	Variant get_param(PS3DE::BodyParameter in_param) const;

	void set_mode(PS3DE::BodyMode in_mode);
	PS3DE::BodyMode get_mode() const;

	void set_state(PS3DE::BodyState in_state_arg, const Variant &in_variant);
	Variant get_state(PS3DE::BodyState in_state_arg) const;

	_FORCE_INLINE_ void set_continuous_collision_detection(bool in_enable) { continuous_cd = in_enable; }
	_FORCE_INLINE_ bool is_continuous_collision_detection_enabled() const { return continuous_cd; }

	void set_space(OrblitSpace3D *in_space) override;

	void update_mass_properties();
	void reset_mass_properties();

	_FORCE_INLINE_ real_t get_inv_mass() const { return _inv_mass; }
	_FORCE_INLINE_ const Vector3 &get_inv_inertia() const { return _inv_inertia; }
	_FORCE_INLINE_ const Basis &get_inv_inertia_tensor() const { return _inv_inertia_tensor; }
	_FORCE_INLINE_ real_t get_friction() const { return friction; }
	_FORCE_INLINE_ real_t get_bounce() const { return bounce; }

	void set_axis_lock(PS3DE::BodyAxis in_axis, bool lock);
	bool is_axis_locked(PS3DE::BodyAxis in_axis) const;

	void integrate_forces(real_t in_step_arg);
	// Moves the body by its velocity. A rigid body's move touches nothing shared, so many can move at once. A
	// kinematic one may leave the active list, so it moves on one thread.
	void integrate_velocities(real_t in_step_arg);
	// Tells the broadphase and the space's state queries about the move. They are shared, so one thread runs it.
	void commit_move();

	_FORCE_INLINE_ Vector3 get_velocity_in_local_point(const Vector3 &rel_pos) const {
		return linear_velocity + angular_velocity.cross(rel_pos - center_of_mass);
	}

	_FORCE_INLINE_ real_t compute_impulse_denominator(const Vector3 &in_pos_arg, const Vector3 &in_normal) const {
		Vector3 r0 = in_pos_arg - get_transform().origin - center_of_mass;

		Vector3 c0 = (r0).cross(in_normal);

		Vector3 vec = (_inv_inertia_tensor.xform_inv(c0)).cross(r0);

		return _inv_mass + in_normal.dot(vec);
	}

	_FORCE_INLINE_ real_t compute_angular_impulse_denominator(const Vector3 &in_axis) const {
		return in_axis.dot(_inv_inertia_tensor.xform_inv(in_axis));
	}

	//void simulate_motion(const Transform3D& in_xform,real_t in_step_arg);
	void call_queries();
	void wakeup_neighbours();

	bool sleep_test(real_t in_step_arg);

	OrblitBody3D();
	~OrblitBody3D();
};

//add contact inline

void OrblitBody3D::add_contact(const Vector3 &in_local_pos, const Vector3 &in_local_normal, real_t in_depth, int in_local_shape, const Vector3 &in_local_velocity_at_pos, const Vector3 &in_collider_pos, int in_collider_shape, ObjectID in_collider_instance_id, const RID &in_collider, const Vector3 &in_collider_velocity_at_pos, const Vector3 &in_impulse) {
	int c_max = contacts.size();

	if (c_max == 0) {
		return;
	}

	Contact *c = contacts.ptrw();

	int idx = -1;

	if (contact_count < c_max) {
		idx = contact_count++;
	} else {
		real_t least_depth = 1e20;
		int least_deep = -1;
		for (int i = 0; i < c_max; i++) {
			if (i == 0 || c[i].depth < least_depth) {
				least_deep = i;
				least_depth = c[i].depth;
			}
		}

		if (least_deep >= 0 && least_depth < in_depth) {
			idx = least_deep;
		}
		if (idx == -1) {
			return; //none least deepe than this
		}
	}

	c[idx].local_pos = in_local_pos;
	c[idx].local_normal = in_local_normal;
	c[idx].local_velocity_at_pos = in_local_velocity_at_pos;
	c[idx].depth = in_depth;
	c[idx].local_shape = in_local_shape;
	c[idx].collider_pos = in_collider_pos;
	c[idx].collider_shape = in_collider_shape;
	c[idx].collider_instance_id = in_collider_instance_id;
	c[idx].collider = in_collider;
	c[idx].collider_velocity_at_pos = in_collider_velocity_at_pos;
	c[idx].impulse = in_impulse;
}

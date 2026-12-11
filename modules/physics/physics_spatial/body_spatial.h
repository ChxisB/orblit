/**************************************************************************/
/*  body_spatial.h                                                             */

#pragma once

#include "area_spatial.h"
#include "collision_object_spatial.h"

#include "core/containers/vset.h"
#include "systems/physics_spatial/physics_system_spatial_constants.h"

class OrblitConstraint3D;
class OrblitPhysicsDirectBodyState3D;
struct OrblitAreaPull3D;

class OrblitBody3D final : public OrblitCollisionObject3D {
	// It reads the step totals and the contacts, and would otherwise need a getter for each.
	friend class OrblitPhysicsDirectBodyState3D;

	// The solver and the step handle the linear and angular parts together.
	struct Velocity {
		Vector3 linear;
		Vector3 angular;
	};

	struct Load {
		Vector3 force;
		Vector3 torque;

		// A force away from the center of mass also turns the body.
		_FORCE_INLINE_ void push(const Vector3 &in_force, const Vector3 &in_arm) {
			force += in_force;
			torque += in_arm.cross(in_force);
		}
	};

	struct Damping {
		PS3DE::BodyDampMode mode = PS3DE::BODY_DAMP_MODE_COMBINE;
		real_t own = 0.0;

		// The body's own damping adds to what the areas gave, or takes its place.
		[[nodiscard]] real_t combined_with(real_t in_from_areas) const {
			switch (mode) {
				case PS3DE::BODY_DAMP_MODE_COMBINE:
					return in_from_areas + own;
				case PS3DE::BODY_DAMP_MODE_REPLACE:
					return own;
			}
			return in_from_areas;
		}
	};

	struct Contact {
		// This body's side.
		Vector3 local_pos;
		Vector3 local_normal;
		int local_shape = 0;
		Vector3 local_velocity_at_pos;
		// The other side.
		RID collider;
		ObjectID collider_instance_id;
		int collider_shape = 0;
		Vector3 collider_pos;
		Vector3 collider_velocity_at_pos;
		// The touch itself.
		real_t depth = 0.0;
		Vector3 impulse;
	};

	struct ForceIntegrationCallbackData {
		Callable callable;
		Variant udata;
	};

	PS3DE::BodyMode mode = PS3DE::BODY_MODE_RIGID;

	Velocity velocity;
	Velocity prev_velocity; // As the last step started.
	Velocity constant_velocity; // Set from outside. A kinematic body adds the way to its target to this.
	Velocity biased_velocity; // Pushes overlapping bodies apart and is dropped after the step.
	Load applied; // Cleared by each step.
	Load constant; // Stays until it is set again.

	// What the areas and the body add up to for the current step.
	Vector3 gravity;
	real_t total_linear_damp = 0.0;
	real_t total_angular_damp = 0.0;

	real_t bounce = 0.0;
	real_t friction = 1.0;
	real_t gravity_scale = 1.0;
	Damping linear_damping;
	Damping angular_damping;
	uint16_t locked_axis = 0;

	// Mass as set from outside. An inertia with a component of zero or less is left to the shapes.
	real_t mass = 1.0;
	Vector3 inertia;
	bool calculate_inertia = true;
	bool calculate_center_of_mass = true;

	// Derived mass properties. The inverse inertia lies along the principal axes.
	real_t _inv_mass = 1.0;
	Vector3 _inv_inertia;
	Basis principal_inertia_axes_local;
	Vector3 center_of_mass_local;
	// The same in world orientation, relative to the body's origin.
	Basis _inv_inertia_tensor;
	Basis principal_inertia_axes;
	Vector3 center_of_mass;

	bool active = true;
	bool can_sleep = true;
	// An asked-for sleep lasts through shape changes, until something else wakes the body.
	bool sleep_requested = false;
	bool first_time_kinematic = false;
	bool continuous_cd = false;
	bool omit_force_integration = false;
	real_t still_time = 0.0;
	Transform3D new_transform; // Where a kinematic body is heading. A rigid one keeps where it came from.

	SelfList<OrblitBody3D> active_list{ this };
	SelfList<OrblitBody3D> mass_properties_update_list{ this };
	SelfList<OrblitBody3D> direct_state_query_list{ this };

	VSet<RID> exceptions;
	// A flat list, because the step walks every active body's constraints each step.
	LocalVector<OrblitConstraint3D *> constraints;
	Vector<AreaCMP> areas;
	Vector<Contact> contacts; // Empty until the user asks for contact reports.
	int contact_count = 0;

	Callable body_state_callback;
	ForceIntegrationCallbackData *fi_callback_data = nullptr;
	OrblitPhysicsDirectBodyState3D *direct_state = nullptr;

	uint64_t island_step = 0;
	uint32_t island_node = 0;

	void _mass_properties_changed();
	void _derive_mass_from_shapes();
	void _use_custom_inertia();
	void _set_inertia(const Vector3 &in_inertia);
	void _update_transform_dependent();

	void _become_immovable(PS3DE::BodyMode in_previous);
	void _place(const Transform3D &in_transform);
	void _set_state_transform(const Transform3D &in_transform);
	void _set_sleeping(bool in_sleep);
	void _leave_space_lists();
	void _shapes_changed() override;

	[[nodiscard]] OrblitAreaPull3D _pull_from_areas();
	void _follow_kinematic_target(real_t in_step_arg);
	void _accelerate(real_t in_step_arg);
	void _hold_locked_axes();
	void _arrive_at_target();
	[[nodiscard]] Transform3D _advanced_transform(real_t in_step_arg) const;
	void _call_force_integration(const Variant &in_state);

	// A free slot, or the shallowest contact when this one is deeper. Less than zero drops it.
	[[nodiscard]] _FORCE_INLINE_ int _contact_slot_for(real_t in_depth) const {
		if (contact_count < contacts.size()) {
			return contact_count;
		}
		const Contact *held = contacts.ptr();
		int shallowest = 0;
		for (int i = 1; i < contacts.size(); i++) {
			if (held[i].depth < held[shallowest].depth) {
				shallowest = i;
			}
		}
		return held[shallowest].depth < in_depth ? shallowest : -1;
	}

public:
	OrblitBody3D();
	~OrblitBody3D() override;

	void set_space(OrblitSpace3D *in_space) override;

	void set_mode(PS3DE::BodyMode in_mode);
	[[nodiscard]] PS3DE::BodyMode get_mode() const { return mode; }
	void set_param(PS3DE::BodyParameter in_param, const Variant &in_value);
	[[nodiscard]] Variant get_param(PS3DE::BodyParameter in_param) const;
	void set_state(PS3DE::BodyState in_state_arg, const Variant &in_variant);
	[[nodiscard]] Variant get_state(PS3DE::BodyState in_state_arg) const;

	void set_state_sync_callback(const Callable &in_callable) { body_state_callback = in_callable; }
	void set_force_integration_callback(const Callable &in_callable, const Variant &in_udata = Variant());
	OrblitPhysicsDirectBodyState3D *get_direct_state();
	void call_queries();

	void integrate_forces(real_t in_step_arg);
	// Moves the body by its velocity. A rigid body's move touches nothing shared, so many can move at once. A
	// kinematic one may leave the active list, so it moves on one thread.
	void integrate_velocities(real_t in_step_arg);
	// Tells the broadphase and the space's state queries about the move. They are shared, so one thread runs it.
	void commit_move();

	void set_active(bool in_active);
	[[nodiscard]] _FORCE_INLINE_ bool is_active() const { return active; }
	_FORCE_INLINE_ void wakeup() {
		if (get_space() && mode >= PS3DE::BODY_MODE_RIGID) {
			set_active(true);
		}
	}
	void wakeup_neighbours();
	bool sleep_test(real_t in_step_arg);

	_FORCE_INLINE_ void set_continuous_collision_detection(bool in_enable) { continuous_cd = in_enable; }
	[[nodiscard]] _FORCE_INLINE_ bool is_continuous_collision_detection_enabled() const { return continuous_cd; }
	_FORCE_INLINE_ void set_omit_force_integration(bool in_omit_force_integration) { omit_force_integration = in_omit_force_integration; }
	[[nodiscard]] _FORCE_INLINE_ bool get_omit_force_integration() const { return omit_force_integration; }

	void set_axis_lock(PS3DE::BodyAxis in_axis, bool lock);
	[[nodiscard]] bool is_axis_locked(PS3DE::BodyAxis in_axis) const;

	// Mass properties.
	void update_mass_properties();
	void reset_mass_properties();
	[[nodiscard]] _FORCE_INLINE_ real_t get_inv_mass() const { return _inv_mass; }
	[[nodiscard]] _FORCE_INLINE_ const Vector3 &get_inv_inertia() const { return _inv_inertia; }
	[[nodiscard]] _FORCE_INLINE_ const Basis &get_inv_inertia_tensor() const { return _inv_inertia_tensor; }
	[[nodiscard]] _FORCE_INLINE_ Basis get_principal_inertia_axes() const { return principal_inertia_axes; }
	[[nodiscard]] _FORCE_INLINE_ Vector3 get_center_of_mass() const { return center_of_mass; }
	[[nodiscard]] _FORCE_INLINE_ Vector3 get_center_of_mass_local() const { return center_of_mass_local; }
	[[nodiscard]] _FORCE_INLINE_ real_t get_friction() const { return friction; }
	[[nodiscard]] _FORCE_INLINE_ real_t get_bounce() const { return bounce; }

	// Velocities.
	_FORCE_INLINE_ void set_linear_velocity(const Vector3 &in_velocity) { velocity.linear = in_velocity; }
	[[nodiscard]] _FORCE_INLINE_ Vector3 get_linear_velocity() const { return velocity.linear; }
	_FORCE_INLINE_ void set_angular_velocity(const Vector3 &in_velocity) { velocity.angular = in_velocity; }
	[[nodiscard]] _FORCE_INLINE_ Vector3 get_angular_velocity() const { return velocity.angular; }
	[[nodiscard]] _FORCE_INLINE_ Vector3 get_prev_linear_velocity() const { return prev_velocity.linear; }
	[[nodiscard]] _FORCE_INLINE_ Vector3 get_prev_angular_velocity() const { return prev_velocity.angular; }
	[[nodiscard]] _FORCE_INLINE_ const Vector3 &get_biased_linear_velocity() const { return biased_velocity.linear; }
	[[nodiscard]] _FORCE_INLINE_ const Vector3 &get_biased_angular_velocity() const { return biased_velocity.angular; }
	[[nodiscard]] _FORCE_INLINE_ Vector3 get_velocity_in_local_point(const Vector3 &rel_pos) const {
		return velocity.linear + velocity.angular.cross(rel_pos - center_of_mass);
	}

	// The contact solver works on copies of the velocities and hands them back in one go.
	_FORCE_INLINE_ void set_solver_velocities(const Vector3 &in_linear, const Vector3 &in_angular, const Vector3 &in_biased_linear, const Vector3 &in_biased_angular) {
		velocity = { in_linear, in_angular };
		biased_velocity = { in_biased_linear, in_biased_angular };
	}

	// Impulses change the velocity at once.
	_FORCE_INLINE_ void apply_central_impulse(const Vector3 &in_impulse) { velocity.linear += in_impulse * _inv_mass; }
	_FORCE_INLINE_ void apply_torque_impulse(const Vector3 &in_impulse) { velocity.angular += _inv_inertia_tensor.xform(in_impulse); }
	_FORCE_INLINE_ void apply_impulse(const Vector3 &in_impulse, const Vector3 &in_position = Vector3()) {
		apply_central_impulse(in_impulse);
		apply_torque_impulse((in_position - center_of_mass).cross(in_impulse));
	}
	// A negative limit leaves the turn unlimited. Zero leaves the turn out.
	_FORCE_INLINE_ void apply_bias_impulse(const Vector3 &in_impulse, const Vector3 &in_position = Vector3(), real_t in_max_delta_av = -1.0) {
		biased_velocity.linear += in_impulse * _inv_mass;
		if (in_max_delta_av == 0.0) {
			return;
		}
		Vector3 delta_av = _inv_inertia_tensor.xform((in_position - center_of_mass).cross(in_impulse));
		if (in_max_delta_av > 0 && delta_av.length() > in_max_delta_av) {
			delta_av = delta_av.normalized() * in_max_delta_av;
		}
		biased_velocity.angular += delta_av;
	}

	// Forces act over the next step, and constant ones over every step.
	_FORCE_INLINE_ void apply_central_force(const Vector3 &in_force) { applied.force += in_force; }
	_FORCE_INLINE_ void apply_force(const Vector3 &in_force, const Vector3 &in_position = Vector3()) { applied.push(in_force, in_position - center_of_mass); }
	_FORCE_INLINE_ void apply_torque(const Vector3 &in_torque) { applied.torque += in_torque; }
	_FORCE_INLINE_ void add_constant_central_force(const Vector3 &in_force) { constant.force += in_force; }
	_FORCE_INLINE_ void add_constant_force(const Vector3 &in_force, const Vector3 &in_position = Vector3()) { constant.push(in_force, in_position - center_of_mass); }
	_FORCE_INLINE_ void add_constant_torque(const Vector3 &in_torque) { constant.torque += in_torque; }
	void set_constant_force(const Vector3 &in_force) { constant.force = in_force; }
	void set_constant_torque(const Vector3 &in_torque) { constant.torque = in_torque; }
	[[nodiscard]] Vector3 get_constant_force() const { return constant.force; }
	[[nodiscard]] Vector3 get_constant_torque() const { return constant.torque; }

	// An area is listed once, however many of its shapes overlap the body.
	_FORCE_INLINE_ void add_area(OrblitArea3D *in_area) {
		const int at = areas.find(AreaCMP(in_area));
		if (at < 0) {
			areas.ordered_insert(AreaCMP(in_area));
		} else {
			areas.write[at].refCount++;
		}
	}
	_FORCE_INLINE_ void remove_area(OrblitArea3D *in_area) {
		const int at = areas.find(AreaCMP(in_area));
		if (at >= 0 && --areas.write[at].refCount < 1) {
			areas.remove_at(at);
		}
	}

	_FORCE_INLINE_ void set_max_contacts_reported(int in_size_arg) {
		RETURN_IF_BAD_INDEX(in_size_arg, PS3DC::MAX_CONTACTS_REPORTED_3D_MAX);
		contacts.resize(in_size_arg);
		contact_count = 0;
		// A kinematic body only tests for contacts while it is active.
		if (in_size_arg > 0 && mode == PS3DE::BODY_MODE_KINEMATIC) {
			set_active(true);
		}
	}
	[[nodiscard]] _FORCE_INLINE_ int get_max_contacts_reported() const { return contacts.size(); }
	[[nodiscard]] _FORCE_INLINE_ bool can_report_contacts() const { return !contacts.is_empty(); }

	_FORCE_INLINE_ void add_contact(const Vector3 &in_local_pos, const Vector3 &in_local_normal, real_t in_depth, int in_local_shape, const Vector3 &in_local_velocity_at_pos, const Vector3 &in_collider_pos, int in_collider_shape, ObjectID in_collider_instance_id, const RID &in_collider, const Vector3 &in_collider_velocity_at_pos, const Vector3 &in_impulse) {
		if (contacts.is_empty()) {
			return;
		}
		const int slot = _contact_slot_for(in_depth);
		if (slot < 0) {
			return;
		}
		if (slot == contact_count) {
			contact_count++;
		}
		contacts.write[slot] = { in_local_pos, in_local_normal, in_local_shape, in_local_velocity_at_pos, in_collider, in_collider_instance_id, in_collider_shape, in_collider_pos, in_collider_velocity_at_pos, in_depth, in_impulse };
	}

	_FORCE_INLINE_ void add_exception(const RID &in_exception) { exceptions.insert(in_exception); }
	_FORCE_INLINE_ void remove_exception(const RID &in_exception) { exceptions.erase(in_exception); }
	[[nodiscard]] _FORCE_INLINE_ bool has_exception(const RID &in_exception) const { return exceptions.has(in_exception); }
	[[nodiscard]] _FORCE_INLINE_ const VSet<RID> &get_exceptions() const { return exceptions; }

	_FORCE_INLINE_ void add_constraint(OrblitConstraint3D *in_constraint) { constraints.push_back(in_constraint); }
	// shortcut: removal scans the body's list, fine for tens of pairs; keep a slot index in the constraint if a body with thousands of pairs churns.
	_FORCE_INLINE_ void remove_constraint(OrblitConstraint3D *in_constraint) {
		const int64_t index = constraints.find(in_constraint);
		if (index >= 0) {
			constraints.remove_at_unordered(index);
		}
	}
	[[nodiscard]] const LocalVector<OrblitConstraint3D *> &get_constraints() const { return constraints; }
	_FORCE_INLINE_ void clear_constraints() { constraints.clear(); }

	// Marks of the step that has put the body into an island, and its node there.
	[[nodiscard]] _FORCE_INLINE_ uint64_t get_island_step() const { return island_step; }
	_FORCE_INLINE_ void set_island_step(uint64_t in_step_arg) { island_step = in_step_arg; }
	[[nodiscard]] _FORCE_INLINE_ uint32_t get_island_node() const { return island_node; }
	_FORCE_INLINE_ void set_island_node(uint32_t in_node_arg) { island_node = in_node_arg; }
};

/**************************************************************************/
/*  body_planar.h                                                             */

#pragma once

#include "area_planar.h"
#include "collision_object_planar.h"

#include "core/containers/list.h"
#include "core/containers/pair.h"
#include "core/containers/vset.h"
#include "core/variant/variant.h"
#include "systems/physics_planar/physics_system_planar_constants.h"

class OrblitConstraint2D;
class OrblitPhysicsDirectBodyState2D;

class OrblitBody2D : public OrblitCollisionObject2D {
	PS2DE::BodyMode mode = PS2DE::BODY_MODE_RIGID;

	Vector2 biased_linear_velocity;
	real_t biased_angular_velocity = 0.0;

	Vector2 linear_velocity;
	real_t angular_velocity = 0.0;

	Vector2 prev_linear_velocity;
	real_t prev_angular_velocity = 0.0;

	Vector2 constant_linear_velocity;
	real_t constant_angular_velocity = 0.0;

	PS2DE::BodyDampMode linear_damp_mode = PS2DE::BODY_DAMP_MODE_COMBINE;
	PS2DE::BodyDampMode angular_damp_mode = PS2DE::BODY_DAMP_MODE_COMBINE;

	real_t linear_damp = 0.0;
	real_t angular_damp = 0.0;

	real_t total_linear_damp = 0.0;
	real_t total_angular_damp = 0.0;

	real_t gravity_scale = 1.0;

	real_t bounce = 0.0;
	real_t friction = 1.0;

	real_t mass = 1.0;
	real_t _inv_mass = 1.0;

	real_t inertia = 0.0;
	real_t _inv_inertia = 0.0;

	Vector2 center_of_mass_local;
	Vector2 center_of_mass;

	bool calculate_inertia = true;
	bool calculate_center_of_mass = true;

	Vector2 gravity;

	real_t still_time = 0.0;

	Vector2 applied_force;
	real_t applied_torque = 0.0;

	Vector2 constant_force;
	real_t constant_torque = 0.0;

	SelfList<OrblitBody2D> active_list;
	SelfList<OrblitBody2D> mass_properties_update_list;
	SelfList<OrblitBody2D> direct_state_query_list;

	VSet<RID> exceptions;
	PS2DE::CCDMode continuous_cd_mode = PS2DE::CCD_MODE_DISABLED;
	bool omit_force_integration = false;
	bool active = true;
	bool can_sleep = true;
	// Set by an explicit sleep request and cleared by any wake. Shape changes must not wake such a body.
	bool sleep_requested = false;
	bool first_time_kinematic = false;
	void _mass_properties_changed();
	virtual void _shapes_changed() override;
	Transform2D new_transform;

	List<Pair<OrblitConstraint2D *, int>> constraint_list;

	struct AreaCMP {
		OrblitArea2D *area = nullptr;
		int refCount = 0;
		_FORCE_INLINE_ bool operator==(const AreaCMP &in_cmp) const { return area->get_self() == in_cmp.area->get_self(); }
		_FORCE_INLINE_ bool operator<(const AreaCMP &in_cmp) const { return area->get_priority() < in_cmp.area->get_priority(); }
		_FORCE_INLINE_ AreaCMP() {}
		_FORCE_INLINE_ AreaCMP(OrblitArea2D *in_area) {
			area = in_area;
			refCount = 1;
		}
	};

	Vector<AreaCMP> areas;

	struct Contact {
		Vector2 local_pos;
		Vector2 local_normal;
		Vector2 local_velocity_at_pos;
		real_t depth = 0.0;
		int local_shape = 0;
		Vector2 collider_pos;
		int collider_shape = 0;
		ObjectID collider_instance_id;
		RID collider;
		Vector2 collider_velocity_at_pos;
		Vector2 impulse;
	};

	Vector<Contact> contacts; //no contacts by default
	int contact_count = 0;

	Callable body_state_callback;

	struct ForceIntegrationCallbackData {
		Callable callable;
		Variant udata;
	};

	ForceIntegrationCallbackData *fi_callback_data = nullptr;

	OrblitPhysicsDirectBodyState2D *direct_state = nullptr;

	uint64_t island_step = 0;

	void _update_transform_dependent();

	[[nodiscard]] real_t _get_enabled_shape_area() const;
	void _compute_center_of_mass(real_t in_total_area);
	void _compute_inertia(real_t in_total_area);
	void _compute_rigid_mass_properties();

	void _set_mass(real_t in_mass);
	void _set_inertia(real_t in_inertia);
	void _set_transform_state(const Transform2D &in_transform);
	void _set_sleeping(bool in_sleeping);

	void _apply_area_gravity(const OrblitArea2D *in_area, bool &r_done);
	void _gather_area_effects();
	Vector2 _follow_kinematic_target(real_t in_step_arg);
	void _integrate_applied_forces(real_t in_step_arg);
	void _finish_kinematic_step();

	friend class OrblitPhysicsDirectBodyState2D; // i give up, too many functions to expose

public:
	void set_state_sync_callback(const Callable &in_callable);
	void set_force_integration_callback(const Callable &in_callable, const Variant &in_udata = Variant());

	OrblitPhysicsDirectBodyState2D *get_direct_state();

	_FORCE_INLINE_ void add_area(OrblitArea2D *in_area) {
		int index = areas.find(AreaCMP(in_area));
		if (index > -1) {
			areas.write[index].refCount += 1;
		} else {
			areas.ordered_insert(AreaCMP(in_area));
		}
	}

	_FORCE_INLINE_ void remove_area(OrblitArea2D *in_area) {
		int index = areas.find(AreaCMP(in_area));
		if (index > -1) {
			areas.write[index].refCount -= 1;
			if (areas[index].refCount < 1) {
				areas.remove_at(index);
			}
		}
	}

	_FORCE_INLINE_ void set_max_contacts_reported(int in_size_arg) {
		RETURN_IF_BAD_INDEX(in_size_arg, PS2DC::MAX_CONTACTS_REPORTED_2D_MAX);
		contacts.resize(in_size_arg);
		contact_count = 0;
		if (mode == PS2DE::BODY_MODE_KINEMATIC && in_size_arg) {
			set_active(true);
		}
	}

	_FORCE_INLINE_ int get_max_contacts_reported() const { return contacts.size(); }

	_FORCE_INLINE_ bool can_report_contacts() const { return !contacts.is_empty(); }
	_FORCE_INLINE_ void add_contact(const Vector2 &in_local_pos, const Vector2 &in_local_normal, real_t in_depth, int in_local_shape, const Vector2 &in_local_velocity_at_pos, const Vector2 &in_collider_pos, int in_collider_shape, ObjectID in_collider_instance_id, const RID &in_collider, const Vector2 &in_collider_velocity_at_pos, const Vector2 &in_impulse);

	_FORCE_INLINE_ void add_exception(const RID &in_exception) { exceptions.insert(in_exception); }
	_FORCE_INLINE_ void remove_exception(const RID &in_exception) { exceptions.erase(in_exception); }
	_FORCE_INLINE_ bool has_exception(const RID &in_exception) const { return exceptions.has(in_exception); }
	_FORCE_INLINE_ const VSet<RID> &get_exceptions() const { return exceptions; }

	_FORCE_INLINE_ uint64_t get_island_step() const { return island_step; }
	_FORCE_INLINE_ void set_island_step(uint64_t in_step_arg) { island_step = in_step_arg; }

	_FORCE_INLINE_ void add_constraint(OrblitConstraint2D *in_constraint, int in_pos_arg) { constraint_list.push_back({ in_constraint, in_pos_arg }); }
	_FORCE_INLINE_ void remove_constraint(OrblitConstraint2D *in_constraint, int in_pos_arg) { constraint_list.erase({ in_constraint, in_pos_arg }); }
	const List<Pair<OrblitConstraint2D *, int>> &get_constraint_list() const { return constraint_list; }
	_FORCE_INLINE_ void clear_constraint_list() { constraint_list.clear(); }

	_FORCE_INLINE_ void set_omit_force_integration(bool in_omit_force_integration) { omit_force_integration = in_omit_force_integration; }
	_FORCE_INLINE_ bool get_omit_force_integration() const { return omit_force_integration; }

	_FORCE_INLINE_ void set_linear_velocity(const Vector2 &in_velocity) { linear_velocity = in_velocity; }
	_FORCE_INLINE_ Vector2 get_linear_velocity() const { return linear_velocity; }

	_FORCE_INLINE_ void set_angular_velocity(real_t in_velocity) { angular_velocity = in_velocity; }
	_FORCE_INLINE_ real_t get_angular_velocity() const { return angular_velocity; }

	_FORCE_INLINE_ Vector2 get_prev_linear_velocity() const { return prev_linear_velocity; }
	_FORCE_INLINE_ real_t get_prev_angular_velocity() const { return prev_angular_velocity; }

	_FORCE_INLINE_ void set_biased_linear_velocity(const Vector2 &in_velocity) { biased_linear_velocity = in_velocity; }
	_FORCE_INLINE_ Vector2 get_biased_linear_velocity() const { return biased_linear_velocity; }

	_FORCE_INLINE_ void set_biased_angular_velocity(real_t in_velocity) { biased_angular_velocity = in_velocity; }
	_FORCE_INLINE_ real_t get_biased_angular_velocity() const { return biased_angular_velocity; }

	_FORCE_INLINE_ void apply_central_impulse(const Vector2 &in_impulse) {
		linear_velocity += in_impulse * _inv_mass;
	}

	_FORCE_INLINE_ void apply_impulse(const Vector2 &in_impulse, const Vector2 &in_position = Vector2()) {
		linear_velocity += in_impulse * _inv_mass;
		angular_velocity += _inv_inertia * (in_position - center_of_mass).cross(in_impulse);
	}

	_FORCE_INLINE_ void apply_torque_impulse(real_t in_torque) {
		angular_velocity += _inv_inertia * in_torque;
	}

	_FORCE_INLINE_ void apply_bias_impulse(const Vector2 &in_impulse, const Vector2 &in_position = Vector2(), real_t in_max_delta_av = -1.0) {
		biased_linear_velocity += in_impulse * _inv_mass;
		if (in_max_delta_av != 0.0) {
			real_t delta_av = _inv_inertia * (in_position - center_of_mass).cross(in_impulse);
			if (in_max_delta_av > 0 && delta_av > in_max_delta_av) {
				delta_av = in_max_delta_av;
			}
			biased_angular_velocity += delta_av;
		}
	}

	_FORCE_INLINE_ void apply_central_force(const Vector2 &in_force) {
		applied_force += in_force;
	}

	_FORCE_INLINE_ void apply_force(const Vector2 &in_force, const Vector2 &in_position = Vector2()) {
		applied_force += in_force;
		applied_torque += (in_position - center_of_mass).cross(in_force);
	}

	_FORCE_INLINE_ void apply_torque(real_t in_torque) {
		applied_torque += in_torque;
	}

	_FORCE_INLINE_ void add_constant_central_force(const Vector2 &in_force) {
		constant_force += in_force;
	}

	_FORCE_INLINE_ void add_constant_force(const Vector2 &in_force, const Vector2 &in_position = Vector2()) {
		constant_force += in_force;
		constant_torque += (in_position - center_of_mass).cross(in_force);
	}

	_FORCE_INLINE_ void add_constant_torque(real_t in_torque) {
		constant_torque += in_torque;
	}

	void set_constant_force(const Vector2 &in_force) { constant_force = in_force; }
	Vector2 get_constant_force() const { return constant_force; }

	void set_constant_torque(real_t in_torque) { constant_torque = in_torque; }
	real_t get_constant_torque() const { return constant_torque; }

	void set_active(bool in_active);
	_FORCE_INLINE_ bool is_active() const { return active; }

	_FORCE_INLINE_ void wakeup() {
		if ((!get_space()) || mode == PS2DE::BODY_MODE_STATIC || mode == PS2DE::BODY_MODE_KINEMATIC) {
			return;
		}
		set_active(true);
	}

	void set_param(PS2DE::BodyParameter in_param, const Variant &in_value);
	Variant get_param(PS2DE::BodyParameter in_param) const;

	void set_mode(PS2DE::BodyMode in_mode);
	PS2DE::BodyMode get_mode() const;

	void set_state(PS2DE::BodyState in_state_arg, const Variant &in_variant);
	Variant get_state(PS2DE::BodyState in_state_arg) const;

	_FORCE_INLINE_ void set_continuous_collision_detection_mode(PS2DE::CCDMode in_mode) { continuous_cd_mode = in_mode; }
	_FORCE_INLINE_ PS2DE::CCDMode get_continuous_collision_detection_mode() const { return continuous_cd_mode; }

	void set_space(OrblitSpace2D *in_space) override;

	void update_mass_properties();
	void reset_mass_properties();

	_FORCE_INLINE_ const Vector2 &get_center_of_mass() const { return center_of_mass; }
	_FORCE_INLINE_ const Vector2 &get_center_of_mass_local() const { return center_of_mass_local; }
	_FORCE_INLINE_ real_t get_inv_mass() const { return _inv_mass; }
	_FORCE_INLINE_ real_t get_inv_inertia() const { return _inv_inertia; }
	_FORCE_INLINE_ real_t get_friction() const { return friction; }
	_FORCE_INLINE_ real_t get_bounce() const { return bounce; }

	void integrate_forces(real_t in_step_arg);
	void integrate_velocities(real_t in_step_arg);

	_FORCE_INLINE_ Vector2 get_velocity_in_local_point(const Vector2 &rel_pos) const {
		return linear_velocity + Vector2(-angular_velocity * (rel_pos.y - center_of_mass.y), angular_velocity * (rel_pos.x - center_of_mass.x));
	}

	_FORCE_INLINE_ Vector2 get_motion() const {
		if (mode > PS2DE::BODY_MODE_KINEMATIC) {
			return new_transform.get_origin() - get_transform().get_origin();
		} else if (mode == PS2DE::BODY_MODE_KINEMATIC) {
			return get_transform().get_origin() - new_transform.get_origin(); //kinematic simulates forward
		}
		return Vector2();
	}

	void call_queries();
	void wakeup_neighbours();

	bool sleep_test(real_t in_step_arg);

	OrblitBody2D();
	~OrblitBody2D();
};

//add contact inline

void OrblitBody2D::add_contact(const Vector2 &in_local_pos, const Vector2 &in_local_normal, real_t in_depth, int in_local_shape, const Vector2 &in_local_velocity_at_pos, const Vector2 &in_collider_pos, int in_collider_shape, ObjectID in_collider_instance_id, const RID &in_collider, const Vector2 &in_collider_velocity_at_pos, const Vector2 &in_impulse) {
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

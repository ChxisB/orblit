/**************************************************************************/
/*  body_spatial.cpp                                                           */

#include "body_spatial.h"

#include "area_pull_spatial.h"
#include "body_direct_state_spatial.h"
#include "body_mass_spatial.h"
#include "constraint_spatial.h"
#include "space_spatial.h"

OrblitBody3D::OrblitBody3D() :
		OrblitCollisionObject3D(TYPE_BODY) {
	_set_static(false);
}

OrblitBody3D::~OrblitBody3D() {
	heap_delete(fi_callback_data);
	heap_delete(direct_state);
}

void OrblitBody3D::_mass_properties_changed() {
	if (get_space() && !mass_properties_update_list.in_list()) {
		get_space()->body_add_to_mass_properties_update_list(&mass_properties_update_list);
	}
}

void OrblitBody3D::_update_transform_dependent() {
	const Basis &orientation = get_transform().basis;
	center_of_mass = orientation.xform(center_of_mass_local);
	principal_inertia_axes = orientation * principal_inertia_axes_local;
	// The inverse inertia is diagonal in the principal axes. Turn it into world orientation.
	_inv_inertia_tensor = principal_inertia_axes * Basis::from_scale(_inv_inertia) * principal_inertia_axes.transposed();
}

void OrblitBody3D::_derive_mass_from_shapes() {
	const OrblitShapeMass3D mass_shapes(*this);
	if (calculate_center_of_mass) {
		center_of_mass_local = mass_shapes.center_of_mass(mass);
	}
	if (!calculate_inertia) {
		return;
	}

	Basis tensor = mass_shapes.inertia_tensor(mass, center_of_mass_local);
	// A positive component set from outside replaces what the shapes give on that axis.
	for (int axis = 0; axis < 3; axis++) {
		if (inertia[axis] > 0.0) {
			tensor[axis][axis] = inertia[axis];
		}
	}
	principal_inertia_axes_local = tensor.diagonalize().transposed();
	_inv_inertia = tensor.get_main_diagonal().inverse();
}

void OrblitBody3D::update_mass_properties() {
	switch (mode) {
		case PS3DE::BODY_MODE_RIGID:
			_derive_mass_from_shapes();
			_inv_mass = mass ? 1.0 / mass : 0.0;
			break;
		case PS3DE::BODY_MODE_KINEMATIC:
		case PS3DE::BODY_MODE_STATIC:
			_inv_inertia = Vector3();
			_inv_mass = 0;
			break;
		case PS3DE::BODY_MODE_RIGID_LINEAR:
			_inv_inertia_tensor.set_zero();
			_inv_mass = 1.0 / mass;
			break;
	}

	_update_transform_dependent();
}

void OrblitBody3D::reset_mass_properties() {
	calculate_inertia = true;
	calculate_center_of_mass = true;
	_mass_properties_changed();
}

// An inertia given in full is used as it is, along the body's own axes.
void OrblitBody3D::_use_custom_inertia() {
	principal_inertia_axes_local = Basis();
	_inv_inertia = inertia.inverse();
	_update_transform_dependent();
}

void OrblitBody3D::_set_inertia(const Vector3 &in_inertia) {
	inertia = in_inertia;
	calculate_inertia = inertia.x <= 0.0 || inertia.y <= 0.0 || inertia.z <= 0.0;
	if (mode != PS3DE::BODY_MODE_RIGID) {
		return;
	}
	if (calculate_inertia) {
		_mass_properties_changed();
	} else {
		_use_custom_inertia();
	}
}

void OrblitBody3D::set_param(PS3DE::BodyParameter in_param, const Variant &in_value) {
	switch (in_param) {
		case PS3DE::BODY_PARAM_BOUNCE:
			bounce = in_value;
			break;
		case PS3DE::BODY_PARAM_FRICTION:
			friction = in_value;
			break;
		case PS3DE::BODY_PARAM_MASS: {
			const real_t mass_value = in_value;
			RETURN_IF(mass_value <= 0);
			mass = mass_value;
			if (mode >= PS3DE::BODY_MODE_RIGID) {
				// The queued update recomputes inertia. An impulse applied before the next step needs the new mass.
				_inv_mass = 1.0 / mass;
				_mass_properties_changed();
			}
		} break;
		case PS3DE::BODY_PARAM_INERTIA:
			_set_inertia(in_value);
			break;
		case PS3DE::BODY_PARAM_CENTER_OF_MASS:
			calculate_center_of_mass = false;
			center_of_mass_local = in_value;
			_update_transform_dependent();
			break;
		case PS3DE::BODY_PARAM_GRAVITY_SCALE:
			// A body with no gravity may have fallen asleep in the air. It has to wake to fall.
			if (Math::is_zero_approx(gravity_scale)) {
				wakeup();
			}
			gravity_scale = in_value;
			break;
		case PS3DE::BODY_PARAM_LINEAR_DAMP_MODE:
			linear_damping.mode = (PS3DE::BodyDampMode)(int)in_value;
			break;
		case PS3DE::BODY_PARAM_ANGULAR_DAMP_MODE:
			angular_damping.mode = (PS3DE::BodyDampMode)(int)in_value;
			break;
		case PS3DE::BODY_PARAM_LINEAR_DAMP:
			linear_damping.own = in_value;
			break;
		case PS3DE::BODY_PARAM_ANGULAR_DAMP:
			angular_damping.own = in_value;
			break;
		default:
			break;
	}
}

Variant OrblitBody3D::get_param(PS3DE::BodyParameter in_param) const {
	switch (in_param) {
		case PS3DE::BODY_PARAM_BOUNCE:
			return bounce;
		case PS3DE::BODY_PARAM_FRICTION:
			return friction;
		case PS3DE::BODY_PARAM_MASS:
			return mass;
		case PS3DE::BODY_PARAM_INERTIA:
			return mode == PS3DE::BODY_MODE_RIGID ? _inv_inertia.inverse() : Vector3();
		case PS3DE::BODY_PARAM_CENTER_OF_MASS:
			return center_of_mass_local;
		case PS3DE::BODY_PARAM_GRAVITY_SCALE:
			return gravity_scale;
		case PS3DE::BODY_PARAM_LINEAR_DAMP_MODE:
			return linear_damping.mode;
		case PS3DE::BODY_PARAM_ANGULAR_DAMP_MODE:
			return angular_damping.mode;
		case PS3DE::BODY_PARAM_LINEAR_DAMP:
			return linear_damping.own;
		case PS3DE::BODY_PARAM_ANGULAR_DAMP:
			return angular_damping.own;
		default:
			return 0;
	}
}

// Static and kinematic bodies have no mass to push against, and start at rest.
void OrblitBody3D::_become_immovable(PS3DE::BodyMode in_previous) {
	_set_inv_transform(get_transform().affine_inverse());
	_inv_mass = 0;
	_inv_inertia = Vector3();
	_set_static(mode == PS3DE::BODY_MODE_STATIC);
	// A kinematic body only needs stepping while something asks for its contacts.
	set_active(mode == PS3DE::BODY_MODE_KINEMATIC && contacts.size());
	velocity = Velocity();
	if (mode == PS3DE::BODY_MODE_KINEMATIC && in_previous != mode) {
		first_time_kinematic = true;
	}
	_update_transform_dependent();
}

void OrblitBody3D::set_mode(PS3DE::BodyMode in_mode) {
	const PS3DE::BodyMode previous = mode;
	mode = in_mode;

	switch (in_mode) {
		case PS3DE::BODY_MODE_STATIC:
		case PS3DE::BODY_MODE_KINEMATIC:
			_become_immovable(previous);
			break;
		case PS3DE::BODY_MODE_RIGID:
			_inv_mass = mass > 0 ? (1.0 / mass) : 0;
			if (!calculate_inertia) {
				_use_custom_inertia();
			}
			_mass_properties_changed();
			_set_static(false);
			set_active(true);
			break;
		case PS3DE::BODY_MODE_RIGID_LINEAR:
			_inv_mass = mass > 0 ? (1.0 / mass) : 0;
			_inv_inertia = Vector3();
			velocity.angular = Vector3();
			_update_transform_dependent();
			_set_static(false);
			set_active(true);
			break;
	}
}

void OrblitBody3D::_shapes_changed() {
	_mass_properties_changed();
	if (!sleep_requested) {
		wakeup();
	}
	wakeup_neighbours();
}

void OrblitBody3D::_place(const Transform3D &in_transform) {
	_set_transform(in_transform);
	_set_inv_transform(get_transform().affine_inverse());
}

void OrblitBody3D::_set_state_transform(const Transform3D &in_transform) {
	if (mode == PS3DE::BODY_MODE_KINEMATIC) {
		// The body gets there in the next step, which gives it a velocity on the way.
		new_transform = in_transform;
		set_active(true);
		if (first_time_kinematic) {
			_place(in_transform);
			first_time_kinematic = false;
		}
	} else if (mode == PS3DE::BODY_MODE_STATIC) {
		_place(in_transform);
		wakeup_neighbours();
	} else {
		const Transform3D rigid = in_transform.orthonormalized();
		new_transform = get_transform();
		// Setting the same place again must not wake the body.
		if (new_transform == rigid) {
			return;
		}
		_set_transform(rigid);
		_set_inv_transform(get_transform().inverse());
		_update_transform_dependent();
	}
	wakeup();
}

void OrblitBody3D::_set_sleeping(bool in_sleep) {
	if (mode < PS3DE::BODY_MODE_RIGID) {
		return;
	}
	if (in_sleep) {
		velocity = Velocity();
		sleep_requested = true;
		set_active(false);
	} else {
		// A body that had rested for long would sleep again at the next step.
		still_time = 0.0;
		set_active(true);
	}
}

void OrblitBody3D::set_state(PS3DE::BodyState in_state_arg, const Variant &in_variant) {
	switch (in_state_arg) {
		case PS3DE::BODY_STATE_TRANSFORM:
			_set_state_transform(in_variant);
			break;
		case PS3DE::BODY_STATE_LINEAR_VELOCITY:
			velocity.linear = in_variant;
			constant_velocity.linear = velocity.linear;
			wakeup();
			break;
		case PS3DE::BODY_STATE_ANGULAR_VELOCITY:
			velocity.angular = in_variant;
			constant_velocity.angular = velocity.angular;
			wakeup();
			break;
		case PS3DE::BODY_STATE_SLEEPING:
			_set_sleeping(in_variant);
			break;
		case PS3DE::BODY_STATE_CAN_SLEEP:
			can_sleep = in_variant;
			if (!can_sleep && !active && mode >= PS3DE::BODY_MODE_RIGID) {
				set_active(true);
			}
			break;
	}
}

Variant OrblitBody3D::get_state(PS3DE::BodyState in_state_arg) const {
	switch (in_state_arg) {
		case PS3DE::BODY_STATE_TRANSFORM:
			return get_transform();
		case PS3DE::BODY_STATE_LINEAR_VELOCITY:
			return velocity.linear;
		case PS3DE::BODY_STATE_ANGULAR_VELOCITY:
			return velocity.angular;
		case PS3DE::BODY_STATE_SLEEPING:
			return !active;
		case PS3DE::BODY_STATE_CAN_SLEEP:
			return can_sleep;
	}
	return Variant();
}

void OrblitBody3D::set_active(bool in_active) {
	if (active == in_active) {
		return;
	}
	active = in_active;

	if (in_active) {
		sleep_requested = false;
		// Static bodies can't be active.
		if (mode == PS3DE::BODY_MODE_STATIC) {
			active = false;
			return;
		}
	}
	if (!get_space()) {
		return;
	}
	if (in_active) {
		get_space()->body_add_to_active_list(&active_list);
	} else {
		get_space()->body_remove_from_active_list(&active_list);
	}
}

void OrblitBody3D::_leave_space_lists() {
	OrblitSpace3D *left = get_space();
	if (!left) {
		return;
	}
	if (mass_properties_update_list.in_list()) {
		left->body_remove_from_mass_properties_update_list(&mass_properties_update_list);
	}
	if (active_list.in_list()) {
		left->body_remove_from_active_list(&active_list);
	}
	if (direct_state_query_list.in_list()) {
		left->body_remove_from_state_query_list(&direct_state_query_list);
	}
}

void OrblitBody3D::set_space(OrblitSpace3D *in_space) {
	_leave_space_lists();
	_set_space(in_space);
	if (!get_space()) {
		return;
	}
	_mass_properties_changed();
	if (active && !active_list.in_list()) {
		get_space()->body_add_to_active_list(&active_list);
	}
}

void OrblitBody3D::set_axis_lock(PS3DE::BodyAxis in_axis, bool lock) {
	if (lock) {
		locked_axis |= in_axis;
	} else {
		locked_axis &= ~in_axis;
	}
}

bool OrblitBody3D::is_axis_locked(PS3DE::BodyAxis in_axis) const {
	return locked_axis & in_axis;
}

// Higher priority areas go first, because they can close a sum for the ones below.
OrblitAreaPull3D OrblitBody3D::_pull_from_areas() {
	OrblitAreaPull3D pull(get_transform().origin);
	areas.sort();
	const AreaCMP *overlaps = areas.ptr();
	for (int i = areas.size() - 1; i >= 0 && !pull.is_complete(); i--) {
		pull.blend(*overlaps[i].area);
	}
	return pull;
}

void OrblitBody3D::_follow_kinematic_target(real_t in_step_arg) {
	// The velocity that reaches the target in one step, on top of what was set.
	velocity.linear = constant_velocity.linear + (new_transform.origin - get_transform().origin) / in_step_arg;

	// The turn to the target as an axis and an angle. It is a rough measure for large turns.
	const Basis turn = new_transform.basis.orthonormalized() * get_transform().basis.orthonormalized().transposed();
	Vector3 axis;
	real_t angle;
	turn.get_axis_angle(axis, angle);
	axis.normalize();
	velocity.angular = constant_velocity.angular + axis * (angle / in_step_arg);
}

void OrblitBody3D::_accelerate(real_t in_step_arg) {
	const Vector3 force = gravity * mass + applied.force + constant.force;
	const Vector3 torque = applied.torque + constant.torque;
	// Damping takes a share of the velocity each step, never more than all of it.
	const real_t linear_kept = MAX(0.0, 1.0 - in_step_arg * total_linear_damp);
	const real_t angular_kept = MAX(0.0, 1.0 - in_step_arg * total_angular_damp);

	velocity.linear *= linear_kept;
	velocity.angular *= angular_kept;
	velocity.linear += _inv_mass * force * in_step_arg;
	velocity.angular += _inv_inertia_tensor.xform(torque) * in_step_arg;
}

void OrblitBody3D::integrate_forces(real_t in_step_arg) {
	if (mode == PS3DE::BODY_MODE_STATIC) {
		return;
	}
	RETURN_IF_NULL(get_space());

	OrblitAreaPull3D pull = _pull_from_areas();
	if (!pull.is_complete()) {
		pull.finish_with(get_space()->get_default_area());
	}
	gravity = pull.gravity.total;
	total_linear_damp = pull.linear_damp.total;
	total_angular_damp = pull.angular_damp.total;
	if (!pull.is_complete()) {
		return; // The space has no default area, which finish_with has reported.
	}

	total_linear_damp = linear_damping.combined_with(total_linear_damp);
	total_angular_damp = angular_damping.combined_with(total_angular_damp);
	gravity *= gravity_scale;
	prev_velocity = velocity;

	if (mode == PS3DE::BODY_MODE_KINEMATIC) {
		_follow_kinematic_target(in_step_arg);
	} else {
		if (!omit_force_integration) {
			_accelerate(in_step_arg);
		}
		// A runaway velocity tunnels through thin shapes and feeds the solver, so it is cut before the step.
		velocity.linear = velocity.linear.limit_length(get_space()->get_max_linear_velocity());
		velocity.angular = velocity.angular.limit_length(get_space()->get_max_angular_velocity());
	}

	applied = Load();
	biased_velocity = Velocity();

	// The shapes stretch along the move, so a fast body still meets what it would cross.
	if (continuous_cd) {
		_update_shapes_with_motion(mode == PS3DE::BODY_MODE_KINEMATIC ? new_transform.origin - get_transform().origin : velocity.linear * in_step_arg);
	}

	contact_count = 0;
}

void OrblitBody3D::_hold_locked_axes() {
	for (int axis = 0; axis < 3; axis++) {
		if (is_axis_locked((PS3DE::BodyAxis)(PS3DE::BODY_AXIS_LINEAR_X << axis))) {
			velocity.linear[axis] = 0;
			biased_velocity.linear[axis] = 0;
			new_transform.origin[axis] = get_transform().origin[axis];
		}
		if (is_axis_locked((PS3DE::BodyAxis)(PS3DE::BODY_AXIS_ANGULAR_X << axis))) {
			velocity.angular[axis] = 0;
			biased_velocity.angular[axis] = 0;
		}
	}
}

void OrblitBody3D::_arrive_at_target() {
	_set_transform(new_transform, !continuous_cd);
	_set_inv_transform(new_transform.affine_inverse());
	// A body that has stopped and reports to nobody needs no more steps.
	if (contacts.is_empty() && velocity.linear == Vector3() && velocity.angular == Vector3()) {
		set_active(false);
	}
}

Transform3D OrblitBody3D::_advanced_transform(real_t in_step_arg) const {
	Transform3D next = get_transform();

	const Vector3 turn_rate = velocity.angular + biased_velocity.angular;
	const real_t speed = turn_rate.length();
	if (!Math::is_zero_approx(speed)) {
		// The body turns about its center of mass, which is not always its origin.
		const Basis turn(turn_rate / speed, speed * in_step_arg);
		next.origin += ((Basis() - turn) * next.basis).xform(center_of_mass_local);
		next.basis = turn * next.basis;
		next.orthonormalize();
	}

	next.origin += (velocity.linear + biased_velocity.linear) * in_step_arg;
	return next;
}

void OrblitBody3D::integrate_velocities(real_t in_step_arg) {
	if (mode == PS3DE::BODY_MODE_STATIC) {
		return;
	}
	RETURN_IF_NULL(get_space());

	_hold_locked_axes();
	if (mode == PS3DE::BODY_MODE_KINEMATIC) {
		_arrive_at_target();
		return;
	}

	_set_transform(_advanced_transform(in_step_arg), false);
	_fit_shapes();
	_set_inv_transform(get_transform().inverse());
	_update_transform_dependent();
}

void OrblitBody3D::commit_move() {
	if (mode == PS3DE::BODY_MODE_STATIC || !get_space()) {
		return;
	}
	if (fi_callback_data || body_state_callback.is_valid()) {
		get_space()->body_add_to_state_query_list(&direct_state_query_list);
	}
	_update_broadphase();
}

void OrblitBody3D::wakeup_neighbours() {
	for (const OrblitConstraint3D *c : constraints) {
		OrblitBody3D **n = c->get_body_ptr();
		int bc = c->get_body_count();

		for (int i = 0; i < bc; i++) {
			OrblitBody3D *b = n[i];
			if (b == this || b->mode < PS3DE::BODY_MODE_RIGID) {
				continue;
			}

			if (!b->is_active()) {
				b->set_active(true);
			}
		}
	}
}

void OrblitBody3D::_call_force_integration(const Variant &in_state) {
	if (!fi_callback_data->callable.is_valid()) {
		set_force_integration_callback(Callable());
		return;
	}

	// A copy, because the callback may replace or clear itself while it runs.
	const ForceIntegrationCallbackData running = *fi_callback_data;
	const Variant *arguments[2] = { &in_state, &running.udata };
	const int argument_count = running.udata.get_type() == Variant::NIL ? 1 : 2;
	Variant result;
	Callable::CallError error;
	running.callable.callp(arguments, argument_count, result, error);
}

void OrblitBody3D::call_queries() {
	const Variant state = get_direct_state();
	if (fi_callback_data) {
		_call_force_integration(state);
	}
	if (body_state_callback.is_valid()) {
		const Callable callback = body_state_callback;
		callback.call(state);
	}
}

bool OrblitBody3D::sleep_test(real_t in_step_arg) {
	if (mode < PS3DE::BODY_MODE_RIGID) {
		return true;
	}
	if (!can_sleep) {
		return false;
	}
	RETURN_VALUE_IF_NULL(get_space(), true);

	const real_t linear_threshold = get_space()->get_body_linear_velocity_sleep_threshold();
	const bool still = velocity.angular.length() < get_space()->get_body_angular_velocity_sleep_threshold() && velocity.linear.length_squared() < linear_threshold * linear_threshold;
	if (!still) {
		still_time = 0;
		return false;
	}
	still_time += in_step_arg;
	return still_time > get_space()->get_body_time_to_sleep();
}

void OrblitBody3D::set_force_integration_callback(const Callable &in_callable, const Variant &in_udata) {
	if (!in_callable.is_valid()) {
		heap_delete(fi_callback_data);
		fi_callback_data = nullptr;
		return;
	}
	if (!fi_callback_data) {
		fi_callback_data = heap_new(ForceIntegrationCallbackData);
	}
	fi_callback_data->callable = in_callable;
	fi_callback_data->udata = in_udata;
}

OrblitPhysicsDirectBodyState3D *OrblitBody3D::get_direct_state() {
	if (!direct_state) {
		direct_state = heap_new(OrblitPhysicsDirectBodyState3D);
		direct_state->body = this;
	}
	return direct_state;
}

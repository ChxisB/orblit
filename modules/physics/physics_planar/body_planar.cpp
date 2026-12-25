/**************************************************************************/
/*  body_planar.cpp                                                           */

#include "body_planar.h"

#include "area_planar.h"
#include "body_direct_state_planar.h"
#include "constraint_planar.h"
#include "space_planar.h"

void OrblitBody2D::_mass_properties_changed() {
	if (get_space() && !mass_properties_update_list.in_list()) {
		get_space()->body_add_to_mass_properties_update_list(&mass_properties_update_list);
	}
}

real_t OrblitBody2D::_get_enabled_shape_area() const {
	real_t total_area = 0;
	for (int i = 0; i < get_shape_count(); i++) {
		if (!is_shape_disabled(i)) {
			total_area += get_shape_aabb(i).get_area();
		}
	}
	return total_area;
}

// Mass is spread over the shapes by area, each taken to be centered on its own
// origin.
void OrblitBody2D::_compute_center_of_mass(real_t in_total_area) {
	center_of_mass_local = Vector2();
	if (in_total_area == 0.0) {
		return;
	}
	for (int i = 0; i < get_shape_count(); i++) {
		if (is_shape_disabled(i)) {
			continue;
		}
		const real_t shape_mass = get_shape_aabb(i).get_area() * mass / in_total_area;
		center_of_mass_local += shape_mass * get_shape_transform(i).get_origin();
	}
	center_of_mass_local /= mass;
}

void OrblitBody2D::_compute_inertia(real_t in_total_area) {
	inertia = 0;
	for (int i = 0; i < get_shape_count(); i++) {
		if (is_shape_disabled(i)) {
			continue;
		}
		const real_t area = get_shape_aabb(i).get_area();
		if (area == 0.0) {
			continue;
		}
		const real_t shape_mass = area * mass / in_total_area;
		const Transform2D shape_transform = get_shape_transform(i);
		const Vector2 from_center = shape_transform.get_origin() - center_of_mass_local;
		inertia += get_shape(i)->get_moment_of_inertia(shape_mass, shape_transform.get_scale()) + shape_mass * from_center.length_squared();
	}
}

void OrblitBody2D::_compute_rigid_mass_properties() {
	const real_t total_area = _get_enabled_shape_area();
	if (calculate_center_of_mass) {
		_compute_center_of_mass(total_area);
	}
	if (calculate_inertia) {
		_compute_inertia(total_area);
	}
	_inv_inertia = inertia > 0.0 ? (1.0 / inertia) : 0.0;
	_inv_mass = mass ? 1.0 / mass : 0;
}

void OrblitBody2D::update_mass_properties() {
	switch (mode) {
		case PS2DE::BODY_MODE_RIGID: {
			_compute_rigid_mass_properties();
		} break;
		case PS2DE::BODY_MODE_KINEMATIC:
		case PS2DE::BODY_MODE_STATIC: {
			_inv_inertia = 0;
			_inv_mass = 0;
		} break;
		case PS2DE::BODY_MODE_RIGID_LINEAR: {
			_inv_inertia = 0;
			_inv_mass = 1.0 / mass;
		} break;
	}

	_update_transform_dependent();
}

void OrblitBody2D::reset_mass_properties() {
	calculate_inertia = true;
	calculate_center_of_mass = true;
	_mass_properties_changed();
}

void OrblitBody2D::set_active(bool in_active) {
	if (active == in_active) {
		return;
	}

	active = in_active;

	if (active) {
		sleep_requested = false;
		if (mode == PS2DE::BODY_MODE_STATIC) {
			// Static bodies can't be active.
			active = false;
		} else if (get_space()) {
			get_space()->body_add_to_active_list(&active_list);
		}
	} else if (get_space()) {
		get_space()->body_remove_from_active_list(&active_list);
	}
}

void OrblitBody2D::_set_mass(real_t in_mass) {
	RETURN_IF(in_mass <= 0);
	mass = in_mass;
	if (mode >= PS2DE::BODY_MODE_RIGID) {
		_mass_properties_changed();
	}
}

// Zero or less asks for the inertia to be worked out from the shapes again.
void OrblitBody2D::_set_inertia(real_t in_inertia) {
	calculate_inertia = in_inertia <= 0.0;
	if (!calculate_inertia) {
		inertia = in_inertia;
	}
	if (mode != PS2DE::BODY_MODE_RIGID) {
		return;
	}
	if (calculate_inertia) {
		_mass_properties_changed();
	} else {
		_inv_inertia = 1.0 / inertia;
	}
}

void OrblitBody2D::set_param(PS2DE::BodyParameter in_param, const Variant &in_value) {
	switch (in_param) {
		case PS2DE::BODY_PARAM_BOUNCE: {
			bounce = in_value;
		} break;
		case PS2DE::BODY_PARAM_FRICTION: {
			friction = in_value;
		} break;
		case PS2DE::BODY_PARAM_MASS: {
			_set_mass(in_value);
		} break;
		case PS2DE::BODY_PARAM_INERTIA: {
			_set_inertia(in_value);
		} break;
		case PS2DE::BODY_PARAM_CENTER_OF_MASS: {
			calculate_center_of_mass = false;
			center_of_mass_local = in_value;
			_update_transform_dependent();
		} break;
		case PS2DE::BODY_PARAM_GRAVITY_SCALE: {
			if (Math::is_zero_approx(gravity_scale)) {
				wakeup();
			}
			gravity_scale = in_value;
		} break;
		case PS2DE::BODY_PARAM_LINEAR_DAMP_MODE: {
			linear_damp_mode = (PS2DE::BodyDampMode)(int)in_value;
		} break;
		case PS2DE::BODY_PARAM_ANGULAR_DAMP_MODE: {
			angular_damp_mode = (PS2DE::BodyDampMode)(int)in_value;
		} break;
		case PS2DE::BODY_PARAM_LINEAR_DAMP: {
			linear_damp = in_value;
		} break;
		case PS2DE::BODY_PARAM_ANGULAR_DAMP: {
			angular_damp = in_value;
		} break;
		default: {
		}
	}
}

Variant OrblitBody2D::get_param(PS2DE::BodyParameter in_param) const {
	switch (in_param) {
		case PS2DE::BODY_PARAM_BOUNCE: {
			return bounce;
		}
		case PS2DE::BODY_PARAM_FRICTION: {
			return friction;
		}
		case PS2DE::BODY_PARAM_MASS: {
			return mass;
		}
		case PS2DE::BODY_PARAM_INERTIA: {
			return inertia;
		}
		case PS2DE::BODY_PARAM_CENTER_OF_MASS: {
			return center_of_mass_local;
		}
		case PS2DE::BODY_PARAM_GRAVITY_SCALE: {
			return gravity_scale;
		}
		case PS2DE::BODY_PARAM_LINEAR_DAMP_MODE: {
			return linear_damp_mode;
		}
		case PS2DE::BODY_PARAM_ANGULAR_DAMP_MODE: {
			return angular_damp_mode;
		}
		case PS2DE::BODY_PARAM_LINEAR_DAMP: {
			return linear_damp;
		}
		case PS2DE::BODY_PARAM_ANGULAR_DAMP: {
			return angular_damp;
		}
		default: {
		}
	}

	return 0;
}

void OrblitBody2D::set_mode(PS2DE::BodyMode in_mode) {
	PS2DE::BodyMode prev = mode;
	mode = in_mode;

	switch (in_mode) {
		//CLEAR UP EVERYTHING IN CASE IT NOT WORKS!
		case PS2DE::BODY_MODE_STATIC:
		case PS2DE::BODY_MODE_KINEMATIC: {
			_set_inv_transform(get_transform().affine_inverse());
			_inv_mass = 0;
			_inv_inertia = 0;
			_set_static(in_mode == PS2DE::BODY_MODE_STATIC);
			set_active(in_mode == PS2DE::BODY_MODE_KINEMATIC && contacts.size());
			linear_velocity = Vector2();
			angular_velocity = 0;
			if (mode == PS2DE::BODY_MODE_KINEMATIC && prev != mode) {
				first_time_kinematic = true;
			}
		} break;
		case PS2DE::BODY_MODE_RIGID: {
			_inv_mass = mass > 0 ? (1.0 / mass) : 0;
			if (!calculate_inertia) {
				_inv_inertia = 1.0 / inertia;
			}
			_mass_properties_changed();
			_set_static(false);
			set_active(true);

		} break;
		case PS2DE::BODY_MODE_RIGID_LINEAR: {
			_inv_mass = mass > 0 ? (1.0 / mass) : 0;
			_inv_inertia = 0;
			angular_velocity = 0;
			_set_static(false);
			set_active(true);
		}
	}
}

PS2DE::BodyMode OrblitBody2D::get_mode() const {
	return mode;
}

void OrblitBody2D::_shapes_changed() {
	_mass_properties_changed();
	if (!sleep_requested) {
		wakeup();
	}
	wakeup_neighbours();
}

// A kinematic body moves to the new place over the next step, and a rigid body
// that is already there is left asleep.
void OrblitBody2D::_set_transform_state(const Transform2D &in_transform) {
	if (mode == PS2DE::BODY_MODE_KINEMATIC) {
		new_transform = in_transform;
		set_active(true);
		if (first_time_kinematic) {
			_set_transform(in_transform);
			_set_inv_transform(get_transform().affine_inverse());
			first_time_kinematic = false;
		}
	} else if (mode == PS2DE::BODY_MODE_STATIC) {
		_set_transform(in_transform);
		_set_inv_transform(get_transform().affine_inverse());
		wakeup_neighbours();
	} else {
		const Transform2D orthonormal = in_transform.orthonormalized();
		new_transform = get_transform(); // The old place, for working out motion.
		if (orthonormal == new_transform) {
			return;
		}
		_set_transform(orthonormal);
		_set_inv_transform(get_transform().inverse());
		_update_transform_dependent();
	}
	wakeup();
}

void OrblitBody2D::_set_sleeping(bool in_sleeping) {
	if (mode == PS2DE::BODY_MODE_STATIC || mode == PS2DE::BODY_MODE_KINEMATIC) {
		return;
	}
	if (!in_sleeping) {
		// A body that had rested for long would sleep again at the next step.
		still_time = 0.0;
		set_active(true);
		return;
	}
	linear_velocity = Vector2();
	angular_velocity = 0;
	sleep_requested = true;
	set_active(false);
}

void OrblitBody2D::set_state(PS2DE::BodyState in_state_arg, const Variant &in_variant) {
	switch (in_state_arg) {
		case PS2DE::BODY_STATE_TRANSFORM: {
			_set_transform_state(in_variant);
		} break;
		case PS2DE::BODY_STATE_LINEAR_VELOCITY: {
			linear_velocity = in_variant;
			constant_linear_velocity = linear_velocity;
			wakeup();
		} break;
		case PS2DE::BODY_STATE_ANGULAR_VELOCITY: {
			angular_velocity = in_variant;
			constant_angular_velocity = angular_velocity;
			wakeup();
		} break;
		case PS2DE::BODY_STATE_SLEEPING: {
			_set_sleeping(in_variant);
		} break;
		case PS2DE::BODY_STATE_CAN_SLEEP: {
			can_sleep = in_variant;
			if (mode >= PS2DE::BODY_MODE_RIGID && !active && !can_sleep) {
				set_active(true);
			}
		} break;
	}
}

Variant OrblitBody2D::get_state(PS2DE::BodyState in_state_arg) const {
	switch (in_state_arg) {
		case PS2DE::BODY_STATE_TRANSFORM: {
			return get_transform();
		}
		case PS2DE::BODY_STATE_LINEAR_VELOCITY: {
			return linear_velocity;
		}
		case PS2DE::BODY_STATE_ANGULAR_VELOCITY: {
			return angular_velocity;
		}
		case PS2DE::BODY_STATE_SLEEPING: {
			return !is_active();
		}
		case PS2DE::BODY_STATE_CAN_SLEEP: {
			return can_sleep;
		}
	}

	return Variant();
}

void OrblitBody2D::set_space(OrblitSpace2D *in_space) {
	if (get_space()) {
		wakeup_neighbours();

		if (mass_properties_update_list.in_list()) {
			get_space()->body_remove_from_mass_properties_update_list(&mass_properties_update_list);
		}
		if (active_list.in_list()) {
			get_space()->body_remove_from_active_list(&active_list);
		}
		if (direct_state_query_list.in_list()) {
			get_space()->body_remove_from_state_query_list(&direct_state_query_list);
		}
	}

	_set_space(in_space);

	if (get_space()) {
		_mass_properties_changed();

		if (active && !active_list.in_list()) {
			get_space()->body_add_to_active_list(&active_list);
		}
	}
}

void OrblitBody2D::_update_transform_dependent() {
	center_of_mass = get_transform().basis_xform(center_of_mass_local);
}

static PS2DE::AreaSpaceOverrideMode override_mode(const OrblitArea2D *in_area, PS2DE::AreaParameter in_param) {
	return (PS2DE::AreaSpaceOverrideMode)(int)in_area->get_param(in_param);
}

// Whether areas of lower priority are left out after one with this mode.
static bool is_last_override(PS2DE::AreaSpaceOverrideMode in_mode) {
	return in_mode == PS2DE::AREA_SPACE_OVERRIDE_COMBINE_REPLACE || in_mode == PS2DE::AREA_SPACE_OVERRIDE_REPLACE;
}

template <typename T>
static void apply_override(PS2DE::AreaSpaceOverrideMode in_mode, const T &in_value, T &r_total) {
	switch (in_mode) {
		case PS2DE::AREA_SPACE_OVERRIDE_COMBINE:
		case PS2DE::AREA_SPACE_OVERRIDE_COMBINE_REPLACE: {
			r_total += in_value;
		} break;
		case PS2DE::AREA_SPACE_OVERRIDE_REPLACE:
		case PS2DE::AREA_SPACE_OVERRIDE_REPLACE_COMBINE: {
			r_total = in_value;
		} break;
		default: {
		}
	}
}

void OrblitBody2D::_apply_area_gravity(const OrblitArea2D *in_area, bool &r_done) {
	if (r_done) {
		return;
	}
	const PS2DE::AreaSpaceOverrideMode area_mode = override_mode(in_area, PS2DE::AREA_PARAM_GRAVITY_OVERRIDE_MODE);
	if (area_mode == PS2DE::AREA_SPACE_OVERRIDE_DISABLED) {
		return;
	}
	Vector2 area_gravity;
	in_area->compute_gravity(get_transform().get_origin(), area_gravity);
	apply_override(area_mode, area_gravity, gravity);
	r_done = is_last_override(area_mode);
}

static void apply_area_damp(PS2DE::AreaSpaceOverrideMode in_mode, real_t in_damp, real_t &r_total, bool &r_done) {
	if (!r_done) {
		apply_override(in_mode, in_damp, r_total);
		r_done = is_last_override(in_mode);
	}
}

// Gravity and damping come from the overlapping areas in priority order, then
// from the space's default area for whatever no area closed off.
void OrblitBody2D::_gather_area_effects() {
	gravity = Vector2(0, 0);
	total_linear_damp = 0.0;
	total_angular_damp = 0.0;

	bool gravity_done = false;
	bool linear_done = false;
	bool angular_done = false;

	areas.sort();
	for (int i = areas.size() - 1; i >= 0; i--) {
		const OrblitArea2D *area = areas[i].area;
		_apply_area_gravity(area, gravity_done);
		apply_area_damp(override_mode(area, PS2DE::AREA_PARAM_LINEAR_DAMP_OVERRIDE_MODE), area->get_linear_damp(), total_linear_damp, linear_done);
		apply_area_damp(override_mode(area, PS2DE::AREA_PARAM_ANGULAR_DAMP_OVERRIDE_MODE), area->get_angular_damp(), total_angular_damp, angular_done);
		if (gravity_done && linear_done && angular_done) {
			return;
		}
	}

	const OrblitArea2D *default_area = get_space()->get_default_area();
	RETURN_IF_NULL(default_area);

	if (!gravity_done) {
		Vector2 default_gravity;
		default_area->compute_gravity(get_transform().get_origin(), default_gravity);
		gravity += default_gravity;
	}
	if (!linear_done) {
		total_linear_damp += default_area->get_linear_damp();
	}
	if (!angular_done) {
		total_angular_damp += default_area->get_angular_damp();
	}
}

static void apply_body_damp(PS2DE::BodyDampMode in_mode, real_t in_damp, real_t &r_total) {
	switch (in_mode) {
		case PS2DE::BODY_DAMP_MODE_COMBINE: {
			r_total += in_damp;
		} break;
		case PS2DE::BODY_DAMP_MODE_REPLACE: {
			r_total = in_damp;
		} break;
	}
}

// A kinematic body's velocity is read from where it has been told to go.
Vector2 OrblitBody2D::_follow_kinematic_target(real_t in_step_arg) {
	const Vector2 motion = new_transform.get_origin() - get_transform().get_origin();
	linear_velocity = constant_linear_velocity + motion / in_step_arg;

	const real_t rot = new_transform.get_rotation() - get_transform().get_rotation();
	angular_velocity = constant_angular_velocity + std::remainder(rot, 2.0 * Math::PI) / in_step_arg;
	return motion;
}

void OrblitBody2D::_integrate_applied_forces(real_t in_step_arg) {
	const Vector2 force = gravity * mass + applied_force + constant_force;
	const real_t torque = applied_torque + constant_torque;

	// Damping stops at zero rather than reversing the velocity.
	real_t linear_keep = 1.0 - in_step_arg * total_linear_damp;
	if (linear_keep < 0) {
		linear_keep = 0;
	}
	real_t angular_keep = 1.0 - in_step_arg * total_angular_damp;
	if (angular_keep < 0) {
		angular_keep = 0;
	}

	linear_velocity *= linear_keep;
	angular_velocity *= angular_keep;

	linear_velocity += _inv_mass * force * in_step_arg;
	angular_velocity += _inv_inertia * torque * in_step_arg;
}

void OrblitBody2D::integrate_forces(real_t in_step_arg) {
	if (mode == PS2DE::BODY_MODE_STATIC) {
		return;
	}

	RETURN_IF_NULL(get_space());

	_gather_area_effects();
	apply_body_damp(linear_damp_mode, linear_damp, total_linear_damp);
	apply_body_damp(angular_damp_mode, angular_damp, total_angular_damp);
	gravity *= gravity_scale;

	prev_linear_velocity = linear_velocity;
	prev_angular_velocity = angular_velocity;

	Vector2 motion;
	const bool casts_motion = continuous_cd_mode != PS2DE::CCD_MODE_DISABLED;
	if (mode == PS2DE::BODY_MODE_KINEMATIC) {
		motion = _follow_kinematic_target(in_step_arg);
	} else {
		// The direct state may take over integration.
		if (!omit_force_integration) {
			_integrate_applied_forces(in_step_arg);
		}
		if (casts_motion) {
			motion = linear_velocity * in_step_arg;
		}
	}

	applied_force = Vector2();
	applied_torque = 0.0;

	biased_angular_velocity = 0.0;
	biased_linear_velocity = Vector2();

	if (casts_motion) { // Shapes stretch along the motion for the cast.
		_update_shapes_with_motion(motion);
	}

	contact_count = 0;
}

void OrblitBody2D::_finish_kinematic_step() {
	_set_transform(new_transform, continuous_cd_mode == PS2DE::CCD_MODE_DISABLED);
	_set_inv_transform(new_transform.affine_inverse());
	if (contacts.is_empty() && linear_velocity == Vector2() && angular_velocity == 0) {
		set_active(false); // It stopped moving.
	}
}

void OrblitBody2D::integrate_velocities(real_t in_step_arg) {
	if (mode == PS2DE::BODY_MODE_STATIC) {
		return;
	}

	RETURN_IF_NULL(get_space());

	if (fi_callback_data || body_state_callback.is_valid()) {
		get_space()->body_add_to_state_query_list(&direct_state_query_list);
	}

	if (mode == PS2DE::BODY_MODE_KINEMATIC) {
		_finish_kinematic_step();
		return;
	}

	const real_t angle_delta = (angular_velocity + biased_angular_velocity) * in_step_arg;
	const real_t angle = get_transform().get_rotation() + angle_delta;
	Vector2 position = get_transform().get_origin() + (linear_velocity + biased_linear_velocity) * in_step_arg;

	// The body turns about its center of mass, not its origin.
	if (center_of_mass.length_squared() > CMP_EPSILON2) {
		position += center_of_mass - center_of_mass.rotated(angle_delta);
	}

	_set_transform(Transform2D(angle, position), continuous_cd_mode == PS2DE::CCD_MODE_DISABLED);
	_set_inv_transform(get_transform().inverse());

	if (continuous_cd_mode != PS2DE::CCD_MODE_DISABLED) {
		new_transform = get_transform();
	}

	_update_transform_dependent();
}

void OrblitBody2D::wakeup_neighbours() {
	for (const Pair<OrblitConstraint2D *, int> &E : constraint_list) {
		const OrblitConstraint2D *c = E.first;
		OrblitBody2D **n = c->get_body_ptr();
		int bc = c->get_body_count();

		for (int i = 0; i < bc; i++) {
			if (i == E.second) {
				continue;
			}
			OrblitBody2D *b = n[i];
			if (b->mode < PS2DE::BODY_MODE_RIGID) {
				continue;
			}

			if (!b->is_active()) {
				b->set_active(true);
			}
		}
	}
}

void OrblitBody2D::call_queries() {
	Variant direct_state_variant = get_direct_state();

	if (fi_callback_data) {
		if (!fi_callback_data->callable.is_valid()) {
			set_force_integration_callback(Callable());
		} else {
			// The user data argument is left out when none was given.
			const Variant *arguments[2] = { &direct_state_variant, &fi_callback_data->udata };
			const int argument_count = fi_callback_data->udata.get_type() != Variant::NIL ? 2 : 1;
			Callable::CallError error;
			Variant result;
			fi_callback_data->callable.callp(arguments, argument_count, result, error);
		}
	}

	if (body_state_callback.is_valid()) {
		body_state_callback.call(direct_state_variant);
	}
}

bool OrblitBody2D::sleep_test(real_t in_step_arg) {
	if (mode == PS2DE::BODY_MODE_STATIC || mode == PS2DE::BODY_MODE_KINEMATIC) {
		return true;
	}
	if (!can_sleep) {
		return false;
	}

	RETURN_VALUE_IF_NULL(get_space(), true);

	const real_t linear_threshold = get_space()->get_body_linear_velocity_sleep_threshold();
	const bool still = Math::abs(angular_velocity) < get_space()->get_body_angular_velocity_sleep_threshold() &&
			linear_velocity.length_squared() < linear_threshold * linear_threshold;
	if (!still) {
		still_time = 0;
		return false;
	}
	still_time += in_step_arg;
	return still_time > get_space()->get_body_time_to_sleep();
}

void OrblitBody2D::set_state_sync_callback(const Callable &in_callable) {
	body_state_callback = in_callable;
}

void OrblitBody2D::set_force_integration_callback(const Callable &in_callable, const Variant &in_udata) {
	if (in_callable.is_valid()) {
		if (!fi_callback_data) {
			fi_callback_data = heap_new(ForceIntegrationCallbackData);
		}
		fi_callback_data->callable = in_callable;
		fi_callback_data->udata = in_udata;
	} else if (fi_callback_data) {
		heap_delete(fi_callback_data);
		fi_callback_data = nullptr;
	}
}

OrblitPhysicsDirectBodyState2D *OrblitBody2D::get_direct_state() {
	if (!direct_state) {
		direct_state = heap_new(OrblitPhysicsDirectBodyState2D);
		direct_state->body = this;
	}
	return direct_state;
}

OrblitBody2D::OrblitBody2D() :
		OrblitCollisionObject2D(TYPE_BODY),
		active_list(this),
		mass_properties_update_list(this),
		direct_state_query_list(this) {
	_set_static(false);
}

OrblitBody2D::~OrblitBody2D() {
	heap_delete(fi_callback_data);
	heap_delete(direct_state);
}

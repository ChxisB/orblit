/**************************************************************************/
/*  body_spatial.cpp                                                           */

#include "body_spatial.h"

#include "area_spatial.h"
#include "body_direct_state_spatial.h"
#include "constraint_spatial.h"
#include "space_spatial.h"

void OrblitBody3D::_mass_properties_changed() {
	if (get_space() && !mass_properties_update_list.in_list()) {
		get_space()->body_add_to_mass_properties_update_list(&mass_properties_update_list);
	}
}

void OrblitBody3D::_update_transform_dependent() {
	center_of_mass = get_transform().basis.xform(center_of_mass_local);
	principal_inertia_axes = get_transform().basis * principal_inertia_axes_local;

	// Update inertia tensor.
	Basis tb = principal_inertia_axes;
	Basis tbt = tb.transposed();
	Basis diag;
	diag.scale(_inv_inertia);
	_inv_inertia_tensor = tb * diag * tbt;
}

void OrblitBody3D::update_mass_properties() {
	// Update shapes and motions.

	switch (mode) {
		case PS3DE::BODY_MODE_RIGID: {
			real_t total_area = 0;
			for (int i = 0; i < get_shape_count(); i++) {
				if (is_shape_disabled(i)) {
					continue;
				}

				total_area += get_shape_area(i);
			}

			if (calculate_center_of_mass) {
				// We have to recompute the center of mass.
				center_of_mass_local.zero();

				if (total_area != 0.0) {
					for (int i = 0; i < get_shape_count(); i++) {
						if (is_shape_disabled(i)) {
							continue;
						}

						real_t area = get_shape_area(i);

						real_t mass_new = area * mass / total_area;

						// NOTE: we assume that the shape origin is also its center of mass.
						center_of_mass_local += mass_new * get_shape_transform(i).origin;
					}

					center_of_mass_local /= mass;
				}
			}

			if (calculate_inertia) {
				// Recompute the inertia tensor.
				Basis inertia_tensor;
				inertia_tensor.set_zero();
				bool inertia_set = false;

				for (int i = 0; i < get_shape_count(); i++) {
					if (is_shape_disabled(i)) {
						continue;
					}

					real_t area = get_shape_area(i);
					if (area == 0.0) {
						continue;
					}

					inertia_set = true;

					const OrblitShape3D *shape = get_shape(i);

					real_t mass_new = area * mass / total_area;

					Basis shape_inertia_tensor = Basis::from_scale(shape->get_moment_of_inertia(mass_new));
					Transform3D shape_transform = get_shape_transform(i);
					Basis shape_basis = shape_transform.basis.orthonormalized();

					// NOTE: we don't take the scale of collision shapes into account when computing the inertia tensor!
					shape_inertia_tensor = shape_basis * shape_inertia_tensor * shape_basis.transposed();

					Vector3 shape_origin = shape_transform.origin - center_of_mass_local;
					inertia_tensor += shape_inertia_tensor + (Basis() * shape_origin.dot(shape_origin) - shape_origin.outer(shape_origin)) * mass_new;
				}

				// Set the inertia to a valid value when there are no valid shapes.
				if (!inertia_set) {
					inertia_tensor = Basis();
				}

				// Handle partial custom inertia.
				if (inertia.x > 0.0) {
					inertia_tensor[0][0] = inertia.x;
				}
				if (inertia.y > 0.0) {
					inertia_tensor[1][1] = inertia.y;
				}
				if (inertia.z > 0.0) {
					inertia_tensor[2][2] = inertia.z;
				}

				// Compute the principal axes of inertia.
				principal_inertia_axes_local = inertia_tensor.diagonalize().transposed();
				_inv_inertia = inertia_tensor.get_main_diagonal().inverse();
			}

			if (mass) {
				_inv_mass = 1.0 / mass;
			} else {
				_inv_mass = 0;
			}

		} break;
		case PS3DE::BODY_MODE_KINEMATIC:
		case PS3DE::BODY_MODE_STATIC: {
			_inv_inertia = Vector3();
			_inv_mass = 0;
		} break;
		case PS3DE::BODY_MODE_RIGID_LINEAR: {
			_inv_inertia_tensor.set_zero();
			_inv_mass = 1.0 / mass;

		} break;
	}

	_update_transform_dependent();
}

void OrblitBody3D::reset_mass_properties() {
	calculate_inertia = true;
	calculate_center_of_mass = true;
	_mass_properties_changed();
}

void OrblitBody3D::set_active(bool in_active) {
	if (active == in_active) {
		return;
	}

	active = in_active;

	if (active) {
		sleep_requested = false;
		if (mode == PS3DE::BODY_MODE_STATIC) {
			// Static bodies can't be active.
			active = false;
		} else if (get_space()) {
			get_space()->body_add_to_active_list(&active_list);
		}
	} else if (get_space()) {
		get_space()->body_remove_from_active_list(&active_list);
	}
}

void OrblitBody3D::set_param(PS3DE::BodyParameter in_param, const Variant &in_value) {
	switch (in_param) {
		case PS3DE::BODY_PARAM_BOUNCE: {
			bounce = in_value;
		} break;
		case PS3DE::BODY_PARAM_FRICTION: {
			friction = in_value;
		} break;
		case PS3DE::BODY_PARAM_MASS: {
			real_t mass_value = in_value;
			RETURN_IF(mass_value <= 0);
			mass = mass_value;
			if (mode >= PS3DE::BODY_MODE_RIGID) {
				// The queued update recomputes inertia. An impulse applied before the next step needs the new mass.
				_inv_mass = 1.0 / mass;
				_mass_properties_changed();
			}
		} break;
		case PS3DE::BODY_PARAM_INERTIA: {
			inertia = in_value;
			if ((inertia.x <= 0.0) || (inertia.y <= 0.0) || (inertia.z <= 0.0)) {
				calculate_inertia = true;
				if (mode == PS3DE::BODY_MODE_RIGID) {
					_mass_properties_changed();
				}
			} else {
				calculate_inertia = false;
				if (mode == PS3DE::BODY_MODE_RIGID) {
					principal_inertia_axes_local = Basis();
					_inv_inertia = inertia.inverse();
					_update_transform_dependent();
				}
			}
		} break;
		case PS3DE::BODY_PARAM_CENTER_OF_MASS: {
			calculate_center_of_mass = false;
			center_of_mass_local = in_value;
			_update_transform_dependent();
		} break;
		case PS3DE::BODY_PARAM_GRAVITY_SCALE: {
			if (Math::is_zero_approx(gravity_scale)) {
				wakeup();
			}
			gravity_scale = in_value;
		} break;
		case PS3DE::BODY_PARAM_LINEAR_DAMP_MODE: {
			int mode_value = in_value;
			linear_damp_mode = (PS3DE::BodyDampMode)mode_value;
		} break;
		case PS3DE::BODY_PARAM_ANGULAR_DAMP_MODE: {
			int mode_value = in_value;
			angular_damp_mode = (PS3DE::BodyDampMode)mode_value;
		} break;
		case PS3DE::BODY_PARAM_LINEAR_DAMP: {
			linear_damp = in_value;
		} break;
		case PS3DE::BODY_PARAM_ANGULAR_DAMP: {
			angular_damp = in_value;
		} break;
		default: {
		}
	}
}

Variant OrblitBody3D::get_param(PS3DE::BodyParameter in_param) const {
	switch (in_param) {
		case PS3DE::BODY_PARAM_BOUNCE: {
			return bounce;
		} break;
		case PS3DE::BODY_PARAM_FRICTION: {
			return friction;
		} break;
		case PS3DE::BODY_PARAM_MASS: {
			return mass;
		} break;
		case PS3DE::BODY_PARAM_INERTIA: {
			if (mode == PS3DE::BODY_MODE_RIGID) {
				return _inv_inertia.inverse();
			} else {
				return Vector3();
			}
		} break;
		case PS3DE::BODY_PARAM_CENTER_OF_MASS: {
			return center_of_mass_local;
		} break;
		case PS3DE::BODY_PARAM_GRAVITY_SCALE: {
			return gravity_scale;
		} break;
		case PS3DE::BODY_PARAM_LINEAR_DAMP_MODE: {
			return linear_damp_mode;
		}
		case PS3DE::BODY_PARAM_ANGULAR_DAMP_MODE: {
			return angular_damp_mode;
		}
		case PS3DE::BODY_PARAM_LINEAR_DAMP: {
			return linear_damp;
		} break;
		case PS3DE::BODY_PARAM_ANGULAR_DAMP: {
			return angular_damp;
		} break;

		default: {
		}
	}

	return 0;
}

void OrblitBody3D::set_mode(PS3DE::BodyMode in_mode) {
	PS3DE::BodyMode prev = mode;
	mode = in_mode;

	switch (in_mode) {
		case PS3DE::BODY_MODE_STATIC:
		case PS3DE::BODY_MODE_KINEMATIC: {
			_set_inv_transform(get_transform().affine_inverse());
			_inv_mass = 0;
			_inv_inertia = Vector3();
			_set_static(in_mode == PS3DE::BODY_MODE_STATIC);
			set_active(in_mode == PS3DE::BODY_MODE_KINEMATIC && contacts.size());
			linear_velocity = Vector3();
			angular_velocity = Vector3();
			if (mode == PS3DE::BODY_MODE_KINEMATIC && prev != mode) {
				first_time_kinematic = true;
			}
			_update_transform_dependent();

		} break;
		case PS3DE::BODY_MODE_RIGID: {
			_inv_mass = mass > 0 ? (1.0 / mass) : 0;
			if (!calculate_inertia) {
				principal_inertia_axes_local = Basis();
				_inv_inertia = inertia.inverse();
				_update_transform_dependent();
			}
			_mass_properties_changed();
			_set_static(false);
			set_active(true);

		} break;
		case PS3DE::BODY_MODE_RIGID_LINEAR: {
			_inv_mass = mass > 0 ? (1.0 / mass) : 0;
			_inv_inertia = Vector3();
			angular_velocity = Vector3();
			_update_transform_dependent();
			_set_static(false);
			set_active(true);
		}
	}
}

PS3DE::BodyMode OrblitBody3D::get_mode() const {
	return mode;
}

void OrblitBody3D::_shapes_changed() {
	_mass_properties_changed();
	if (!sleep_requested) {
		wakeup();
	}
	wakeup_neighbours();
}

void OrblitBody3D::set_state(PS3DE::BodyState in_state_arg, const Variant &in_variant) {
	switch (in_state_arg) {
		case PS3DE::BODY_STATE_TRANSFORM: {
			if (mode == PS3DE::BODY_MODE_KINEMATIC) {
				new_transform = in_variant;
				//wakeup_neighbours();
				set_active(true);
				if (first_time_kinematic) {
					_set_transform(in_variant);
					_set_inv_transform(get_transform().affine_inverse());
					first_time_kinematic = false;
				}

			} else if (mode == PS3DE::BODY_MODE_STATIC) {
				_set_transform(in_variant);
				_set_inv_transform(get_transform().affine_inverse());
				wakeup_neighbours();
			} else {
				Transform3D t = in_variant;
				t.orthonormalize();
				new_transform = get_transform(); //used as old to compute motion
				if (new_transform == t) {
					break;
				}
				_set_transform(t);
				_set_inv_transform(get_transform().inverse());
				_update_transform_dependent();
			}
			wakeup();

		} break;
		case PS3DE::BODY_STATE_LINEAR_VELOCITY: {
			linear_velocity = in_variant;
			constant_linear_velocity = linear_velocity;
			wakeup();
		} break;
		case PS3DE::BODY_STATE_ANGULAR_VELOCITY: {
			angular_velocity = in_variant;
			constant_angular_velocity = angular_velocity;
			wakeup();

		} break;
		case PS3DE::BODY_STATE_SLEEPING: {
			if (mode == PS3DE::BODY_MODE_STATIC || mode == PS3DE::BODY_MODE_KINEMATIC) {
				break;
			}
			bool do_sleep = in_variant;
			if (do_sleep) {
				linear_velocity = Vector3();
				//biased_linear_velocity=Vector3();
				angular_velocity = Vector3();
				//biased_angular_velocity=Vector3();
				sleep_requested = true;
				set_active(false);
			} else {
				// A body that had rested for long would sleep again at the next step.
				still_time = 0.0;
				set_active(true);
			}
		} break;
		case PS3DE::BODY_STATE_CAN_SLEEP: {
			can_sleep = in_variant;
			if (mode >= PS3DE::BODY_MODE_RIGID && !active && !can_sleep) {
				set_active(true);
			}

		} break;
	}
}

Variant OrblitBody3D::get_state(PS3DE::BodyState in_state_arg) const {
	switch (in_state_arg) {
		case PS3DE::BODY_STATE_TRANSFORM: {
			return get_transform();
		} break;
		case PS3DE::BODY_STATE_LINEAR_VELOCITY: {
			return linear_velocity;
		} break;
		case PS3DE::BODY_STATE_ANGULAR_VELOCITY: {
			return angular_velocity;
		} break;
		case PS3DE::BODY_STATE_SLEEPING: {
			return !is_active();
		} break;
		case PS3DE::BODY_STATE_CAN_SLEEP: {
			return can_sleep;
		} break;
	}

	return Variant();
}

void OrblitBody3D::set_space(OrblitSpace3D *in_space) {
	if (get_space()) {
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

void OrblitBody3D::integrate_forces(real_t in_step_arg) {
	if (mode == PS3DE::BODY_MODE_STATIC) {
		return;
	}

	RETURN_IF_NULL(get_space());

	int ac = areas.size();

	bool gravity_done = false;
	bool linear_damp_done = false;
	bool angular_damp_done = false;

	bool stopped = false;

	gravity = Vector3(0, 0, 0);

	total_linear_damp = 0.0;
	total_angular_damp = 0.0;

	// Combine gravity and damping from overlapping areas in priority order.
	if (ac) {
		areas.sort();
		const AreaCMP *aa = &areas[0];
		for (int i = ac - 1; i >= 0 && !stopped; i--) {
			if (!gravity_done) {
				PS3DE::AreaSpaceOverrideMode area_gravity_mode = (PS3DE::AreaSpaceOverrideMode)(int)aa[i].area->get_param(PS3DE::AREA_PARAM_GRAVITY_OVERRIDE_MODE);
				if (area_gravity_mode != PS3DE::AREA_SPACE_OVERRIDE_DISABLED) {
					Vector3 area_gravity;
					aa[i].area->compute_gravity(get_transform().get_origin(), area_gravity);
					switch (area_gravity_mode) {
						case PS3DE::AREA_SPACE_OVERRIDE_COMBINE:
						case PS3DE::AREA_SPACE_OVERRIDE_COMBINE_REPLACE: {
							gravity += area_gravity;
							gravity_done = area_gravity_mode == PS3DE::AREA_SPACE_OVERRIDE_COMBINE_REPLACE;
						} break;
						case PS3DE::AREA_SPACE_OVERRIDE_REPLACE:
						case PS3DE::AREA_SPACE_OVERRIDE_REPLACE_COMBINE: {
							gravity = area_gravity;
							gravity_done = area_gravity_mode == PS3DE::AREA_SPACE_OVERRIDE_REPLACE;
						} break;
						default: {
						}
					}
				}
			}
			if (!linear_damp_done) {
				PS3DE::AreaSpaceOverrideMode area_linear_damp_mode = (PS3DE::AreaSpaceOverrideMode)(int)aa[i].area->get_param(PS3DE::AREA_PARAM_LINEAR_DAMP_OVERRIDE_MODE);
				if (area_linear_damp_mode != PS3DE::AREA_SPACE_OVERRIDE_DISABLED) {
					real_t area_linear_damp = aa[i].area->get_linear_damp();
					switch (area_linear_damp_mode) {
						case PS3DE::AREA_SPACE_OVERRIDE_COMBINE:
						case PS3DE::AREA_SPACE_OVERRIDE_COMBINE_REPLACE: {
							total_linear_damp += area_linear_damp;
							linear_damp_done = area_linear_damp_mode == PS3DE::AREA_SPACE_OVERRIDE_COMBINE_REPLACE;
						} break;
						case PS3DE::AREA_SPACE_OVERRIDE_REPLACE:
						case PS3DE::AREA_SPACE_OVERRIDE_REPLACE_COMBINE: {
							total_linear_damp = area_linear_damp;
							linear_damp_done = area_linear_damp_mode == PS3DE::AREA_SPACE_OVERRIDE_REPLACE;
						} break;
						default: {
						}
					}
				}
			}
			if (!angular_damp_done) {
				PS3DE::AreaSpaceOverrideMode area_angular_damp_mode = (PS3DE::AreaSpaceOverrideMode)(int)aa[i].area->get_param(PS3DE::AREA_PARAM_ANGULAR_DAMP_OVERRIDE_MODE);
				if (area_angular_damp_mode != PS3DE::AREA_SPACE_OVERRIDE_DISABLED) {
					real_t area_angular_damp = aa[i].area->get_angular_damp();
					switch (area_angular_damp_mode) {
						case PS3DE::AREA_SPACE_OVERRIDE_COMBINE:
						case PS3DE::AREA_SPACE_OVERRIDE_COMBINE_REPLACE: {
							total_angular_damp += area_angular_damp;
							angular_damp_done = area_angular_damp_mode == PS3DE::AREA_SPACE_OVERRIDE_COMBINE_REPLACE;
						} break;
						case PS3DE::AREA_SPACE_OVERRIDE_REPLACE:
						case PS3DE::AREA_SPACE_OVERRIDE_REPLACE_COMBINE: {
							total_angular_damp = area_angular_damp;
							angular_damp_done = area_angular_damp_mode == PS3DE::AREA_SPACE_OVERRIDE_REPLACE;
						} break;
						default: {
						}
					}
				}
			}
			stopped = gravity_done && linear_damp_done && angular_damp_done;
		}
	}

	// Add default gravity and damping from space area.
	if (!stopped) {
		OrblitArea3D *default_area = get_space()->get_default_area();
		RETURN_IF_NULL(default_area);

		if (!gravity_done) {
			Vector3 default_gravity;
			default_area->compute_gravity(get_transform().get_origin(), default_gravity);
			gravity += default_gravity;
		}

		if (!linear_damp_done) {
			total_linear_damp += default_area->get_linear_damp();
		}

		if (!angular_damp_done) {
			total_angular_damp += default_area->get_angular_damp();
		}
	}

	// Override linear damping with body's value.
	switch (linear_damp_mode) {
		case PS3DE::BODY_DAMP_MODE_COMBINE: {
			total_linear_damp += linear_damp;
		} break;
		case PS3DE::BODY_DAMP_MODE_REPLACE: {
			total_linear_damp = linear_damp;
		} break;
	}

	// Override angular damping with body's value.
	switch (angular_damp_mode) {
		case PS3DE::BODY_DAMP_MODE_COMBINE: {
			total_angular_damp += angular_damp;
		} break;
		case PS3DE::BODY_DAMP_MODE_REPLACE: {
			total_angular_damp = angular_damp;
		} break;
	}

	gravity *= gravity_scale;

	prev_linear_velocity = linear_velocity;
	prev_angular_velocity = angular_velocity;

	Vector3 motion;
	bool do_motion = false;

	if (mode == PS3DE::BODY_MODE_KINEMATIC) {
		//compute motion, angular and etc. velocities from prev transform
		motion = new_transform.origin - get_transform().origin;
		do_motion = is_continuous_collision_detection_enabled();
		linear_velocity = constant_linear_velocity + motion / in_step_arg;

		//compute a FAKE angular velocity, not so easy
		Basis rot = new_transform.basis.orthonormalized() * get_transform().basis.orthonormalized().transposed();
		Vector3 axis;
		real_t angle;

		rot.get_axis_angle(axis, angle);
		axis.normalize();
		angular_velocity = constant_angular_velocity + axis * (angle / in_step_arg);
	} else {
		if (!omit_force_integration) {
			//overridden by direct state query

			Vector3 force = gravity * mass + applied_force + constant_force;
			Vector3 torque = applied_torque + constant_torque;

			real_t damp = 1.0 - in_step_arg * total_linear_damp;

			if (damp < 0) { // reached zero in the given time
				damp = 0;
			}

			real_t angular_damp_new = 1.0 - in_step_arg * total_angular_damp;

			if (angular_damp_new < 0) { // reached zero in the given time
				angular_damp_new = 0;
			}

			linear_velocity *= damp;
			angular_velocity *= angular_damp_new;

			linear_velocity += _inv_mass * force * in_step_arg;
			angular_velocity += _inv_inertia_tensor.xform(torque) * in_step_arg;
		}

		// A runaway velocity tunnels through thin shapes and feeds the solver, so it is cut before the step.
		linear_velocity = linear_velocity.limit_length(get_space()->get_max_linear_velocity());
		angular_velocity = angular_velocity.limit_length(get_space()->get_max_angular_velocity());

		if (continuous_cd) {
			motion = linear_velocity * in_step_arg;
			do_motion = true;
		}
	}

	applied_force = Vector3();
	applied_torque = Vector3();

	biased_angular_velocity = Vector3();
	biased_linear_velocity = Vector3();

	if (do_motion) { //shapes temporarily extend for raycast
		_update_shapes_with_motion(motion);
	}

	contact_count = 0;
}

void OrblitBody3D::integrate_velocities(real_t in_step_arg) {
	if (mode == PS3DE::BODY_MODE_STATIC) {
		return;
	}

	RETURN_IF_NULL(get_space());

	//apply axis lock linear
	for (int i = 0; i < 3; i++) {
		if (is_axis_locked((PS3DE::BodyAxis)(1 << i))) {
			linear_velocity[i] = 0;
			biased_linear_velocity[i] = 0;
			new_transform.origin[i] = get_transform().origin[i];
		}
	}
	//apply axis lock angular
	for (int i = 0; i < 3; i++) {
		if (is_axis_locked((PS3DE::BodyAxis)(1 << (i + 3)))) {
			angular_velocity[i] = 0;
			biased_angular_velocity[i] = 0;
		}
	}

	if (mode == PS3DE::BODY_MODE_KINEMATIC) {
		_set_transform(new_transform, !is_continuous_collision_detection_enabled());
		_set_inv_transform(new_transform.affine_inverse());
		if (contacts.is_empty() && linear_velocity == Vector3() && angular_velocity == Vector3()) {
			set_active(false); //stopped moving, deactivate
		}

		return;
	}

	Vector3 total_angular_velocity = angular_velocity + biased_angular_velocity;

	real_t ang_vel = total_angular_velocity.length();
	Transform3D transform_new = get_transform();

	if (!Math::is_zero_approx(ang_vel)) {
		Vector3 ang_vel_axis = total_angular_velocity / ang_vel;
		Basis rot(ang_vel_axis, ang_vel * in_step_arg);
		Basis identity3(1, 0, 0, 0, 1, 0, 0, 0, 1);
		transform_new.origin += ((identity3 - rot) * transform_new.basis).xform(center_of_mass_local);
		transform_new.basis = rot * transform_new.basis;
		transform_new.orthonormalize();
	}

	Vector3 total_linear_velocity = linear_velocity + biased_linear_velocity;
	/*for(int i=0;i<3;i++) {
		if (axis_lock&(1<<i)) {
			transform_new.origin[i]=0.0;
		}
	}*/

	transform_new.origin += total_linear_velocity * in_step_arg;

	_set_transform(transform_new, false);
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

void OrblitBody3D::call_queries() {
	Variant direct_state_variant = get_direct_state();

	if (fi_callback_data) {
		if (!fi_callback_data->callable.is_valid()) {
			set_force_integration_callback(Callable());
		} else {
			const Variant *vp[2] = { &direct_state_variant, &fi_callback_data->udata };

			Callable::CallError ce;
			int argc = (fi_callback_data->udata.get_type() == Variant::NIL) ? 1 : 2;
			Variant rv;
			fi_callback_data->callable.callp(vp, argc, rv, ce);
		}
	}

	if (body_state_callback.is_valid()) {
		body_state_callback.call(direct_state_variant);
	}
}

bool OrblitBody3D::sleep_test(real_t in_step_arg) {
	if (mode == PS3DE::BODY_MODE_STATIC || mode == PS3DE::BODY_MODE_KINEMATIC) {
		return true;
	} else if (!can_sleep) {
		return false;
	}

	RETURN_VALUE_IF_NULL(get_space(), true);

	if (Math::abs(angular_velocity.length()) < get_space()->get_body_angular_velocity_sleep_threshold() && Math::abs(linear_velocity.length_squared()) < get_space()->get_body_linear_velocity_sleep_threshold() * get_space()->get_body_linear_velocity_sleep_threshold()) {
		still_time += in_step_arg;

		return still_time > get_space()->get_body_time_to_sleep();
	} else {
		still_time = 0; //maybe this should be set to 0 on set_active?
		return false;
	}
}

void OrblitBody3D::set_state_sync_callback(const Callable &in_callable) {
	body_state_callback = in_callable;
}

void OrblitBody3D::set_force_integration_callback(const Callable &in_callable, const Variant &in_udata) {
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

OrblitPhysicsDirectBodyState3D *OrblitBody3D::get_direct_state() {
	if (!direct_state) {
		direct_state = heap_new(OrblitPhysicsDirectBodyState3D);
		direct_state->body = this;
	}
	return direct_state;
}

OrblitBody3D::OrblitBody3D() :
		OrblitCollisionObject3D(TYPE_BODY),
		active_list(this),
		mass_properties_update_list(this),
		direct_state_query_list(this) {
	_set_static(false);
}

OrblitBody3D::~OrblitBody3D() {
	heap_delete(fi_callback_data);
	heap_delete(direct_state);
}

/**************************************************************************/
/*  body_pair_planar.cpp                                                      */

#include "body_pair_planar.h"

#include "collision_solver_planar.h"
#include "space_planar.h"

static constexpr double MIN_VELOCITY = 0.001;
static constexpr double MAX_BIAS_ROTATION = Math::PI / 8;

// The velocity a spin of `in_angular` gives a point at `in_offset`.
static Vector2 spin_velocity(real_t in_angular, const Vector2 &in_offset) {
	return Vector2(-in_angular * in_offset.y, in_angular * in_offset.x);
}

static Vector2 relative_point_velocity(const Vector2 &in_linear_A, real_t in_angular_A, const Vector2 &in_rA, const Vector2 &in_linear_B, real_t in_angular_B, const Vector2 &in_rB) {
	return in_linear_B + spin_velocity(in_angular_B, in_rB) - in_linear_A - spin_velocity(in_angular_A, in_rA);
}

// A shape without its own bias takes the other shape's, or the space's.
static real_t contact_bias_of(const OrblitShape2D *in_shape_A, const OrblitShape2D *in_shape_B, real_t in_space_bias) {
	const real_t bias_A = in_shape_A->get_custom_bias();
	const real_t bias_B = in_shape_B->get_custom_bias();
	if (bias_A == 0 && bias_B == 0) {
		return in_space_bias;
	}
	if (bias_A == 0) {
		return bias_B;
	}
	if (bias_B == 0) {
		return bias_A;
	}
	return (bias_B + bias_A) * 0.5;
}

void OrblitBodyPair2D::_add_contact(const Vector2 &in_point_A, const Vector2 &in_point_B, void *in_self) {
	static_cast<OrblitBodyPair2D *>(in_self)->_record_contact(in_point_A, in_point_B);
}

// Both points are relative to body A's origin.
void OrblitBodyPair2D::_get_contact_points(const Contact &in_contact, Vector2 &r_global_A, Vector2 &r_global_B) const {
	r_global_A = A->get_transform().basis_xform(in_contact.local_A);
	r_global_B = B->get_transform().basis_xform(in_contact.local_B) + offset_B;
}

real_t OrblitBodyPair2D::_depth_along_normal(const Contact &in_contact) const {
	Vector2 global_A, global_B;
	_get_contact_points(in_contact, global_A, global_B);
	return (global_A - global_B).dot(in_contact.normal);
}

int OrblitBodyPair2D::_find_recyclable_contact(const Contact &in_contact) const {
	const real_t radius_squared = space->get_contact_recycle_radius() * space->get_contact_recycle_radius();
	for (int i = 0; i < contact_count; i++) {
		if (contacts[i].local_A.distance_squared_to(in_contact.local_A) < radius_squared &&
				contacts[i].local_B.distance_squared_to(in_contact.local_B) < radius_squared) {
			return i;
		}
	}
	return -1;
}

// Returns -1 when the new contact is shallower than every one held.
int OrblitBodyPair2D::_find_contact_to_replace(const Contact &in_contact) const {
	int least_deep = -1;
	real_t min_depth = _depth_along_normal(in_contact);
	for (int i = 0; i < contact_count; i++) {
		const real_t depth = _depth_along_normal(contacts[i]);
		if (depth < min_depth) {
			min_depth = depth;
			least_deep = i;
		}
	}
	return least_deep;
}

void OrblitBodyPair2D::_record_contact(const Vector2 &in_point_A, const Vector2 &in_point_B) {
	Contact contact;
	contact.local_A = A->get_inv_transform().basis_xform(in_point_A);
	contact.local_B = B->get_inv_transform().basis_xform(in_point_B - offset_B);
	contact.normal = (in_point_A - in_point_B).normalized();
	contact.used = true;

	// A contact close to a held one keeps the impulses built up so far.
	const int recycled = _find_recyclable_contact(contact);
	if (recycled > -1) {
		const Contact &old = contacts[recycled];
		contact.acc_normal_impulse = old.acc_normal_impulse;
		contact.acc_tangent_impulse = old.acc_tangent_impulse;
		contact.acc_bias_impulse = old.acc_bias_impulse;
		contact.acc_bias_impulse_center_of_mass = old.acc_bias_impulse_center_of_mass;
		contacts[recycled] = contact;
		return;
	}

	if (contact_count < MAX_CONTACTS) {
		contacts[contact_count++] = contact;
		return;
	}

	const int replaced = _find_contact_to_replace(contact);
	if (replaced > -1) {
		contacts[replaced] = contact;
	}
}

// A contact is stale once the bodies have pulled or slid apart at it.
bool OrblitBodyPair2D::_has_separated(const Contact &in_contact) const {
	const real_t max_separation = space->get_contact_max_separation();
	Vector2 global_A, global_B;
	_get_contact_points(in_contact, global_A, global_B);
	const real_t depth = (global_A - global_B).dot(in_contact.normal);
	return depth < -max_separation || (global_B + in_contact.normal * depth - global_A).length_squared() > max_separation * max_separation;
}

void OrblitBodyPair2D::_validate_contacts() {
	for (int i = 0; i < contact_count; i++) {
		Contact &c = contacts[i];
		// A contact the last collision test did not report is gone too.
		const bool stale = !c.used || _has_separated(c);
		c.used = false;
		if (!stale) {
			continue;
		}
		if (i + 1 < contact_count) {
			SWAP(contacts[i], contacts[contact_count - 1]);
		}
		i--;
		contact_count--;
	}
}

// Stops a fast body A passing through B by slowing it, so that the next step
// finds the two just overlapping. The lost speed also weakens any bounce.
void OrblitBodyPair2D::_apply_ray_ccd(real_t in_step_arg, const CcdSide &in_A, const CcdSide &in_B) {
	const Vector2 motion = in_A.body->get_linear_velocity() * in_step_arg;
	const real_t motion_length = motion.length();
	if (motion_length < CMP_EPSILON) {
		return;
	}
	const Vector2 motion_normal = motion / motion_length;

	const OrblitShape2D *moving_shape = in_A.body->get_shape(in_A.shape);
	real_t min = 0.0, max = 0.0;
	moving_shape->project_rangev(motion_normal, in_A.xform, min, max);
	// Only a body that covers much of its own size in one step can tunnel.
	if (!(motion_length > (max - min) * 0.3)) {
		return;
	}

	const Transform2D predicted_B = in_B.xform.translated(in_B.body->get_linear_velocity() * in_step_arg);

	// Cast from the point of A that would hit first. Supports are local to A.
	int support_count;
	Vector2 supports[2];
	moving_shape->get_supports(in_A.xform.basis_xform_inv(motion_normal).normalized(), supports, support_count);
	const Vector2 from = in_A.xform.xform(supports[0]);

	const Transform2D to_B = predicted_B.affine_inverse();
	// Starting a little behind the support catches a body already touching.
	const Vector2 local_from = to_B.xform(from - motion * 0.1);
	const Vector2 local_to = to_B.xform(from + motion);

	Vector2 hit_point, hit_normal;
	if (!in_B.body->get_shape(in_B.shape)->intersect_segment(local_from, local_to, hit_point, hit_normal)) {
		return;
	}

	if (moving_shape->allows_one_way_collision() && in_B.body->is_shape_set_as_one_way_collision(in_B.shape)) {
		const Vector2 direction = predicted_B.basis_xform(in_B.body->get_shape_one_way_collision_direction(in_B.shape)).normalized();
		if (direction.dot(motion_normal) < CMP_EPSILON) {
			collided = false;
			oneway_disabled = true;
			return;
		}
	}

	// The extra 1% of body length puts A's support just inside B.
	const real_t new_length = predicted_B.xform(hit_point).distance_to(from) + (max - min) * 0.01;
	in_A.body->set_linear_velocity(motion_normal * (new_length / in_step_arg));
}

// Contacts are worked out relative to body A, to keep precision far from the
// world origin.
void OrblitBodyPair2D::_get_shape_transforms(Transform2D &r_xform_A, Transform2D &r_xform_B) const {
	r_xform_A = A->get_transform().untranslated() * A->get_shape_transform(shape_A);
	Transform2D body_B = B->get_transform();
	body_B.columns[2] -= A->get_transform().get_origin();
	r_xform_B = body_B * B->get_shape_transform(shape_B);
}

// A pair that pushes neither body still runs when either wants a report.
void OrblitBodyPair2D::_choose_responders() {
	collide_A = (A->get_mode() > PS2DE::BODY_MODE_KINEMATIC) && A->collides_with(B);
	collide_B = (B->get_mode() > PS2DE::BODY_MODE_KINEMATIC) && B->collides_with(A);
	report_contacts_only = !collide_A && !collide_B && (A->get_max_contacts_reported() > 0 || B->get_max_contacts_reported() > 0);
}

bool OrblitBodyPair2D::_needs_ray_ccd() const {
	return (collide_A && A->get_continuous_collision_detection_mode() == PS2DE::CCD_MODE_CAST_RAY) ||
			(collide_B && B->get_continuous_collision_detection_mode() == PS2DE::CCD_MODE_CAST_RAY);
}

bool OrblitBodyPair2D::_has_contact_against(const Vector2 &in_direction) const {
	for (int i = 0; i < contact_count; i++) {
		if (!(contacts[i].normal.dot(in_direction) > -CMP_EPSILON)) {
			return true;
		}
	}
	return false;
}

// A one-way shape only takes contacts that arrive from its open side.
bool OrblitBodyPair2D::_is_one_way_pass(const Transform2D &in_xform_A, const Transform2D &in_xform_B) const {
	if (B->get_shape(shape_B)->allows_one_way_collision() && A->is_shape_set_as_one_way_collision(shape_A)) {
		const Vector2 direction = in_xform_A.basis_xform(A->get_shape_one_way_collision_direction(shape_A)).normalized();
		if (!_has_contact_against(direction)) {
			return true;
		}
	}
	if (A->get_shape(shape_A)->allows_one_way_collision() && B->is_shape_set_as_one_way_collision(shape_B)) {
		const Vector2 direction = in_xform_B.basis_xform(B->get_shape_one_way_collision_direction(shape_B)).normalized();
		if (!_has_contact_against(-direction)) {
			return true;
		}
	}
	return false;
}

bool OrblitBodyPair2D::setup(real_t in_step_arg) {
	check_ccd = false;

	if (!A->interacts_with(B) || A->has_exception(B->get_self()) || B->has_exception(A->get_self())) {
		collided = false;
		return false;
	}
	_choose_responders();
	if (!collide_A && !collide_B && !report_contacts_only) {
		collided = false;
		return false;
	}

	offset_B = B->get_transform().get_origin() - A->get_transform().get_origin();
	_validate_contacts();

	Transform2D xform_A, xform_B;
	_get_shape_transforms(xform_A, xform_B);

	Vector2 motion_A, motion_B;
	if (A->get_continuous_collision_detection_mode() == PS2DE::CCD_MODE_CAST_SHAPE) {
		motion_A = A->get_motion();
	}
	if (B->get_continuous_collision_detection_mode() == PS2DE::CCD_MODE_CAST_SHAPE) {
		motion_B = B->get_motion();
	}

	const bool was_colliding = collided;
	collided = OrblitCollisionSolver2D::solve(A->get_shape(shape_A), xform_A, motion_A, B->get_shape(shape_B), xform_B, motion_B, _add_contact, this, &sep_axis);
	if (!collided) {
		oneway_disabled = false;
		check_ccd = _needs_ray_ccd();
		return check_ccd;
	}
	if (oneway_disabled) {
		return false;
	}
	if (!was_colliding && _is_one_way_pass(xform_A, xform_B)) {
		collided = false;
		oneway_disabled = true;
		return false;
	}
	return true;
}

void OrblitBodyPair2D::_run_ray_ccd(real_t in_step_arg) {
	Transform2D xform_A, xform_B;
	_get_shape_transforms(xform_A, xform_B);
	const CcdSide side_A = { A, shape_A, xform_A };
	const CcdSide side_B = { B, shape_B, xform_B };

	if (collide_A && A->get_continuous_collision_detection_mode() == PS2DE::CCD_MODE_CAST_RAY) {
		_apply_ray_ccd(in_step_arg, side_A, side_B);
	}
	if (collide_B && B->get_continuous_collision_detection_mode() == PS2DE::CCD_MODE_CAST_RAY) {
		_apply_ray_ccd(in_step_arg, side_B, side_A);
	}
}

// A body that does not respond counts as immovable.
OrblitBodyPair2D::Response OrblitBodyPair2D::_get_response() const {
	Response response;
	response.inv_mass_A = collide_A ? A->get_inv_mass() : 0.0;
	response.inv_mass_B = collide_B ? B->get_inv_mass() : 0.0;
	response.inv_inertia_A = collide_A ? A->get_inv_inertia() : 0.0;
	response.inv_inertia_B = collide_B ? B->get_inv_inertia() : 0.0;
	return response;
}

static real_t effective_mass(const Vector2 &in_rA, const Vector2 &in_rB, const Vector2 &in_axis, real_t in_inv_mass, real_t in_inv_inertia_A, real_t in_inv_inertia_B) {
	const real_t along_A = in_rA.dot(in_axis);
	const real_t along_B = in_rB.dot(in_axis);
	real_t k = in_inv_mass;
	k += in_inv_inertia_A * (in_rA.dot(in_rA) - along_A * along_A) + in_inv_inertia_B * (in_rB.dot(in_rB) - along_B * along_B);
	return 1.0f / k;
}

void OrblitBodyPair2D::_report_contact(const Contact &in_contact, const Vector2 &in_global_A, const Vector2 &in_global_B) {
	const Vector2 velocity_A = A->get_linear_velocity() + spin_velocity(A->get_angular_velocity(), in_contact.rA);
	const Vector2 velocity_B = B->get_linear_velocity() + spin_velocity(B->get_angular_velocity(), in_contact.rB);
	if (A->can_report_contacts()) {
		A->add_contact(in_global_A, -in_contact.normal, in_contact.depth, shape_A, velocity_A, in_global_B, shape_B, B->get_instance_id(), B->get_self(), velocity_B, in_contact.acc_impulse);
	}
	if (B->can_report_contacts()) {
		B->add_contact(in_global_B, in_contact.normal, in_contact.depth, shape_B, velocity_B, in_global_A, shape_A, A->get_instance_id(), A->get_self(), velocity_A, in_contact.acc_impulse);
	}
}

void OrblitBodyPair2D::_apply_impulses(const Contact &in_contact, const Vector2 &in_impulse) {
	if (collide_A) {
		A->apply_impulse(-in_impulse, in_contact.rA + A->get_center_of_mass());
	}
	if (collide_B) {
		B->apply_impulse(in_impulse, in_contact.rB + B->get_center_of_mass());
	}
}

// Leaves the contact inactive when there is nothing to solve at it.
void OrblitBodyPair2D::_prepare_contact(Contact &r_contact, const StepSettings &in_settings) {
	r_contact.active = false;

	Vector2 global_A, global_B;
	_get_contact_points(r_contact, global_A, global_B);
	const real_t depth = (global_A - global_B).dot(r_contact.normal);
	if (depth <= 0.0) {
		return;
	}

	const Vector2 &offset_A = A->get_transform().get_origin();
#ifdef DEBUG_ENABLED
	if (space->is_debugging_contacts()) {
		space->add_debug_contact(global_A + offset_A);
		space->add_debug_contact(global_B + offset_A);
	}
#endif

	r_contact.rA = global_A - A->get_center_of_mass();
	r_contact.rB = global_B - B->get_center_of_mass() - offset_B;

	const Response &response = in_settings.response;
	const Vector2 tangent = r_contact.normal.orthogonal();
	const real_t inv_mass = response.inv_mass_A + response.inv_mass_B;
	r_contact.mass_normal = effective_mass(r_contact.rA, r_contact.rB, r_contact.normal, inv_mass, response.inv_inertia_A, response.inv_inertia_B);
	r_contact.mass_tangent = effective_mass(r_contact.rA, r_contact.rB, tangent, inv_mass, response.inv_inertia_A, response.inv_inertia_B);
	r_contact.bias = -in_settings.bias * in_settings.inv_step * MIN(0.0f, -depth + in_settings.max_penetration);
	r_contact.depth = depth;

	const Vector2 accumulated = r_contact.acc_normal_impulse * r_contact.normal + r_contact.acc_tangent_impulse * tangent;
	r_contact.acc_impulse -= accumulated;

	if (A->can_report_contacts() || B->can_report_contacts()) {
		_report_contact(r_contact, global_A + offset_A, global_B + offset_A);
	}
	if (report_contacts_only) {
		collided = false;
		return;
	}

	// Warm start from the impulse the last step ended with.
	_apply_impulses(r_contact, accumulated);

	r_contact.bounce = CLAMP(A->get_bounce() + B->get_bounce(), 0, 1);
	if (r_contact.bounce) {
		const Vector2 approach = relative_point_velocity(A->get_prev_linear_velocity(), A->get_prev_angular_velocity(), r_contact.rA, B->get_prev_linear_velocity(), B->get_prev_angular_velocity(), r_contact.rB);
		r_contact.bounce = r_contact.bounce * approach.dot(r_contact.normal);
	}

	r_contact.active = true;
}

bool OrblitBodyPair2D::pre_solve(real_t in_step_arg) {
	if (oneway_disabled) {
		return false;
	}
	if (!collided) {
		if (check_ccd) {
			_run_ray_ccd(in_step_arg);
		}
		return false;
	}

	StepSettings settings;
	settings.inv_step = 1.0 / in_step_arg;
	settings.max_penetration = space->get_contact_max_allowed_penetration();
	settings.bias = contact_bias_of(A->get_shape(shape_A), B->get_shape(shape_B), space->get_contact_bias());
	settings.response = _get_response();

	bool needs_solving = false;
	for (int i = 0; i < contact_count; i++) {
		_prepare_contact(contacts[i], settings);
		needs_solving = needs_solving || contacts[i].active;
	}
	return needs_solving;
}

void OrblitBodyPair2D::_apply_bias_impulses(const Vector2 &in_impulse, const Vector2 &in_position_A, const Vector2 &in_position_B, real_t in_max_delta_av) {
	if (collide_A) {
		A->apply_bias_impulse(-in_impulse, in_position_A, in_max_delta_av);
	}
	if (collide_B) {
		B->apply_bias_impulse(in_impulse, in_position_B, in_max_delta_av);
	}
}

real_t OrblitBodyPair2D::_bias_normal_velocity(const Contact &in_contact) const {
	return relative_point_velocity(A->get_biased_linear_velocity(), A->get_biased_angular_velocity(), in_contact.rA, B->get_biased_linear_velocity(), B->get_biased_angular_velocity(), in_contact.rB).dot(in_contact.normal);
}

// Pushes overlapping bodies apart through the bias velocity, which does not
// carry into the next step.
void OrblitBodyPair2D::_solve_penetration(Contact &r_contact, const Response &in_response, real_t in_max_bias_av) {
	const real_t jbn = (r_contact.bias - _bias_normal_velocity(r_contact)) * r_contact.mass_normal;
	const real_t old_impulse = r_contact.acc_bias_impulse;
	r_contact.acc_bias_impulse = MAX(old_impulse + jbn, 0.0f);
	const Vector2 jb = r_contact.normal * (r_contact.acc_bias_impulse - old_impulse);
	_apply_bias_impulses(jb, r_contact.rA + A->get_center_of_mass(), r_contact.rB + B->get_center_of_mass(), in_max_bias_av);

	// Whatever turning could not fix moves the centers of mass.
	const real_t remaining = -_bias_normal_velocity(r_contact) + r_contact.bias;
	if (!(Math::abs(remaining) > MIN_VELOCITY)) {
		return;
	}
	const real_t jbn_com = remaining / (in_response.inv_mass_A + in_response.inv_mass_B);
	const real_t old_com_impulse = r_contact.acc_bias_impulse_center_of_mass;
	r_contact.acc_bias_impulse_center_of_mass = MAX(old_com_impulse + jbn_com, 0.0f);
	const Vector2 jb_com = r_contact.normal * (r_contact.acc_bias_impulse_center_of_mass - old_com_impulse);
	_apply_bias_impulses(jb_com, A->get_center_of_mass(), B->get_center_of_mass(), 0.0f);
}

void OrblitBodyPair2D::_solve_velocity(Contact &r_contact) {
	const Vector2 dv = relative_point_velocity(A->get_linear_velocity(), A->get_angular_velocity(), r_contact.rA, B->get_linear_velocity(), B->get_angular_velocity(), r_contact.rB);
	const Vector2 tangent = r_contact.normal.orthogonal();

	const real_t jn = -(r_contact.bounce + dv.dot(r_contact.normal)) * r_contact.mass_normal;
	const real_t old_normal = r_contact.acc_normal_impulse;
	r_contact.acc_normal_impulse = MAX(old_normal + jn, 0.0f);

	// Friction can never push harder than the normal impulse allows.
	const real_t friction = Math::abs(MIN(A->get_friction(), B->get_friction()));
	const real_t max_tangent = friction * r_contact.acc_normal_impulse;
	const real_t jt = -dv.dot(tangent) * r_contact.mass_tangent;
	const real_t old_tangent = r_contact.acc_tangent_impulse;
	r_contact.acc_tangent_impulse = CLAMP(old_tangent + jt, -max_tangent, max_tangent);

	const Vector2 j = r_contact.normal * (r_contact.acc_normal_impulse - old_normal) + tangent * (r_contact.acc_tangent_impulse - old_tangent);
	_apply_impulses(r_contact, j);
	r_contact.acc_impulse -= j;
}

void OrblitBodyPair2D::solve(real_t in_step_arg) {
	if (!collided || oneway_disabled) {
		return;
	}

	const real_t max_bias_av = MAX_BIAS_ROTATION / in_step_arg;
	const Response response = _get_response();

	for (int i = 0; i < contact_count; ++i) {
		Contact &c = contacts[i];
		if (!c.active) {
			continue;
		}
		_solve_penetration(c, response, max_bias_av);
		_solve_velocity(c);
	}
}

OrblitBodyPair2D::OrblitBodyPair2D(OrblitBody2D *in_A, int in_shape_A, OrblitBody2D *in_B, int in_shape_B) :
		OrblitConstraint2D(_arr, 2) {
	A = in_A;
	B = in_B;
	shape_A = in_shape_A;
	shape_B = in_shape_B;
	space = A->get_space();
	A->add_constraint(this, 0);
	B->add_constraint(this, 1);
}

OrblitBodyPair2D::~OrblitBodyPair2D() {
	A->remove_constraint(this, 0);
	B->remove_constraint(this, 1);
}

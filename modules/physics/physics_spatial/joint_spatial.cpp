/**************************************************************************/
/*  joint_spatial.cpp                                                          */

#include "joint_spatial.h"

namespace {

// Two rows that push the same way share all of their mass, so the pair has no solution. Below this share of the
// rows' own masses, the pair is treated as that.
constexpr real_t SINGULAR_SHARE = 1e-6;
// The same for three rows.
constexpr real_t SINGULAR_DETERMINANT = 1e-30;

Basis _skew(const Vector3 &in_vector) {
	return Basis(0, -in_vector.z, in_vector.y,
			in_vector.z, 0, -in_vector.x,
			-in_vector.y, in_vector.x, 0);
}

} // namespace

OrblitJoint3D::OrblitJoint3D(OrblitBody3D *in_body_A, OrblitBody3D *in_body_B, const Transform3D &in_frame_A, const Transform3D &in_frame_B) :
		OrblitConstraint3D(body_pair, 2) {
	body_pair[0] = in_body_A;
	body_pair[1] = in_body_B;
	frames[0] = in_frame_A;
	frames[1] = in_frame_B;
	set_pre_solve_needed(false);
	in_body_A->add_constraint(this);
	in_body_B->add_constraint(this);
}

OrblitJoint3D::~OrblitJoint3D() {
	for (int i = 0; i < get_body_count(); i++) {
		OrblitBody3D *body = get_body_ptr()[i];
		if (body) {
			body->remove_constraint(this);
		}
	}
}

bool OrblitJoint3D::setup(real_t in_step_arg) {
	if (!body_pair[0] || !body_pair[1]) {
		return false;
	}
	bool movable = false;
	for (uint32_t side = 0; side < 2; side++) {
		const OrblitBody3D *body = body_pair[side];
		const Transform3D &transform = body->get_transform();
		// A body that is not dynamic takes no impulse. Zero mass and inertia say so without a branch in the solve.
		const bool dynamic = body->get_mode() > PS3DE::BODY_MODE_KINEMATIC;
		End &end = ends[side];
		end.arm = transform.basis.xform(frames[side].origin) - body->get_center_of_mass();
		end.frame = (transform.basis * frames[side].basis).get_rotation_quaternion();
		end.inv_mass = dynamic ? body->get_inv_mass() : 0.0;
		end.inv_inertia = dynamic ? body->get_inv_inertia_tensor() : Basis(0, 0, 0, 0, 0, 0, 0, 0, 0);
		movable |= dynamic;
	}
	const OrblitBody3D *body_A = body_pair[0];
	const OrblitBody3D *body_B = body_pair[1];
	delta_center = (body_B->get_transform().origin + body_B->get_center_of_mass()) - (body_A->get_transform().origin + body_A->get_center_of_mass());
	return movable;
}

OrblitJoint3D::Pose OrblitJoint3D::_pose(const Bodies &in_bodies) const {
	Pose pose;
	for (uint32_t side = 0; side < 2; side++) {
		// The turn so far is small, so half of it is the vector part of the turn's quaternion.
		const Vector3 half = 0.5 * in_bodies.turned[side];
		const Quaternion turn = Quaternion(half.x, half.y, half.z, 1).normalized();
		pose.frame[side] = (turn * ends[side].frame).normalized();
		pose.arm[side] = turn.xform(ends[side].arm);
	}
	pose.separation = (in_bodies.moved[1] - in_bodies.moved[0]) + (pose.arm[1] - pose.arm[0]) + delta_center;
	Quaternion other = pose.frame[1];
	if (pose.frame[0].dot(other) < 0) {
		other = -other;
	}
	pose.relative = (pose.frame[0].inverse() * other).normalized();
	return pose;
}

OrblitJoint3D::Solve OrblitJoint3D::_begin(Bodies &out_bodies, const Step &in_step_arg) const {
	return Solve{ _pose(out_bodies), in_step_arg, out_bodies };
}

OrblitJoint3D::Row OrblitJoint3D::_row(const Vector3 &in_linear, const Vector3 &in_turn_A, const Vector3 &in_turn_B) const {
	Row row;
	row.linear = in_linear;
	row.turn_A = in_turn_A;
	row.turn_B = in_turn_B;
	row.spin_A = ends[0].inv_inertia.xform(in_turn_A);
	row.spin_B = ends[1].inv_inertia.xform(in_turn_B);
	const real_t k = (ends[0].inv_mass + ends[1].inv_mass) * in_linear.length_squared() + in_turn_A.dot(row.spin_A) + in_turn_B.dot(row.spin_B);
	row.mass = k > 0.0 ? 1.0 / k : 0.0;
	return row;
}

OrblitJoint3D::Row OrblitJoint3D::_reversed(const Row &in_row_arg) {
	Row row = in_row_arg;
	row.linear = -in_row_arg.linear;
	row.turn_A = -in_row_arg.turn_A;
	row.turn_B = -in_row_arg.turn_B;
	row.spin_A = -in_row_arg.spin_A;
	row.spin_B = -in_row_arg.spin_B;
	return row;
}

real_t OrblitJoint3D::_speed(const Row &in_row_arg, const Bodies &in_bodies) const {
	return in_row_arg.linear.dot(in_bodies.linear[1] - in_bodies.linear[0]) + in_row_arg.turn_B.dot(in_bodies.angular[1]) - in_row_arg.turn_A.dot(in_bodies.angular[0]);
}

real_t OrblitJoint3D::_coupling(const Row &in_a_arg, const Row &in_b_arg) const {
	return (ends[0].inv_mass + ends[1].inv_mass) * in_a_arg.linear.dot(in_b_arg.linear) + in_b_arg.turn_A.dot(in_a_arg.spin_A) + in_b_arg.turn_B.dot(in_a_arg.spin_B);
}

void OrblitJoint3D::_push(const Row &in_row_arg, real_t in_impulse, Bodies &out_bodies) const {
	out_bodies.linear[0] -= ends[0].inv_mass * in_impulse * in_row_arg.linear;
	out_bodies.angular[0] -= in_impulse * in_row_arg.spin_A;
	out_bodies.linear[1] += ends[1].inv_mass * in_impulse * in_row_arg.linear;
	out_bodies.angular[1] += in_impulse * in_row_arg.spin_B;
}

Vector3 OrblitJoint3D::_axis_of(const Quaternion &in_frame_arg, uint32_t in_index) {
	Vector3 axis;
	axis[in_index] = 1.0;
	return in_frame_arg.xform(axis);
}

OrblitJoint3D::Row OrblitJoint3D::_line_row(const Pose &in_pose, const Vector3 &in_axis) const {
	// The axis turns with body A, so body A's turn moves the point it measures along.
	return _row(in_axis, (in_pose.arm[0] + in_pose.separation).cross(in_axis), in_pose.arm[1].cross(in_axis));
}

OrblitJoint3D::Softness OrblitJoint3D::_spring_of(real_t in_stiffness, real_t in_damping, const Row &in_row_arg, const Step &in_step_arg) {
	Softness soft;
	const real_t denominator = in_damping + in_step_arg.length * in_stiffness;
	if (in_row_arg.mass <= 0.0 || denominator <= 0.0) {
		return soft;
	}
	const real_t a2 = in_step_arg.length * denominator / in_row_arg.mass;
	const real_t a3 = 1.0 / (1.0 + a2);
	soft.mass_scale = float(a2 * a3);
	soft.bias_rate = float(a2 * a3 * in_stiffness / denominator);
	soft.impulse_scale = float(a3 / in_step_arg.count);
	return soft;
}

OrblitJoint3D::Aim OrblitJoint3D::_stop_aim(const Step &in_step_arg, real_t in_gap) {
	Aim aim;
	aim.error = in_gap;
	aim.min_held = 0.0;
	if (in_gap > 0.0) {
		aim.soft.bias_rate = float(in_step_arg.inv_length);
	} else {
		aim.soft = in_step_arg.softness;
	}
	return aim;
}

void OrblitJoint3D::_solve_row(const Solve &in_solve, const Row &in_row_arg, const Aim &in_aim, real_t &out_held) const {
	const Softness &soft = in_aim.soft;
	// The softness has the mass scale folded into its bias rate, so only the speed term takes it here.
	const real_t drift = soft.mass_scale * (_speed(in_row_arg, in_solve.bodies) - in_aim.speed) + soft.bias_rate * in_aim.error;
	const real_t wanted = -in_row_arg.mass * drift - soft.impulse_scale * out_held;
	const real_t impulse = CLAMP(out_held + wanted, in_aim.min_held, in_aim.max_held) - out_held;
	out_held += impulse;
	_push(in_row_arg, impulse, in_solve.bodies);
}

void OrblitJoint3D::_solve_pair(const Solve &in_solve, const Row (&in_rows)[2], const Vector2 &in_error_arg, Vector2 &out_held) const {
	if (in_rows[0].mass <= 0.0 || in_rows[1].mass <= 0.0) {
		return;
	}
	const real_t k_xx = 1.0 / in_rows[0].mass;
	const real_t k_yy = 1.0 / in_rows[1].mass;
	const real_t k_xy = _coupling(in_rows[0], in_rows[1]);
	const real_t determinant = k_xx * k_yy - k_xy * k_xy;
	if (determinant <= SINGULAR_SHARE * k_xx * k_yy) {
		return;
	}
	const Softness &soft = in_solve.step.softness;
	const real_t x = soft.mass_scale * _speed(in_rows[0], in_solve.bodies) + soft.bias_rate * in_error_arg.x;
	const real_t y = soft.mass_scale * _speed(in_rows[1], in_solve.bodies) + soft.bias_rate * in_error_arg.y;
	const Vector2 solution((k_yy * x - k_xy * y) / determinant, (k_xx * y - k_xy * x) / determinant);
	const Vector2 impulse = -solution - soft.impulse_scale * out_held;
	out_held += impulse;
	_push(in_rows[0], impulse.x, in_solve.bodies);
	_push(in_rows[1], impulse.y, in_solve.bodies);
}

void OrblitJoint3D::_collinear_rows(const Pose &in_pose, uint32_t in_free, Row (&out_rows)[2]) const {
	const Quaternion &relative = in_pose.relative;
	const Vector3 vector_part(relative.x, relative.y, relative.z);
	for (uint32_t index = 0; index < 2; index++) {
		Vector3 axis;
		axis[(in_free + 1 + index) % 3] = 1.0;
		// The turn of the frames about this axis changes the vector part of the relative quaternion at half the rate.
		out_rows[index] = _turn_row(0.5 * in_pose.frame[0].xform(relative.w * axis + vector_part.cross(axis)));
	}
}

void OrblitJoint3D::_solve_collinear(const Solve &in_solve, uint32_t in_free, Vector2 &out_held) const {
	Row rows[2];
	_collinear_rows(in_solve.pose, in_free, rows);
	const Quaternion &relative = in_solve.pose.relative;
	const Vector2 error(relative[(in_free + 1) % 3], relative[(in_free + 2) % 3]);
	_solve_pair(in_solve, rows, error, out_held);
}

void OrblitJoint3D::_warm_collinear(const Pose &in_pose, uint32_t in_free, const Vector2 &in_held, Bodies &out_bodies) const {
	Row rows[2];
	_collinear_rows(in_pose, in_free, rows);
	_push(rows[0], in_held.x, out_bodies);
	_push(rows[1], in_held.y, out_bodies);
}

Vector3 OrblitJoint3D::_point_impulse(const Solve &in_solve, const Vector3 &in_held) const {
	const Pose &pose = in_solve.pose;
	const Bodies &bodies = in_solve.bodies;
	const Basis skew_A = _skew(pose.arm[0]);
	const Basis skew_B = _skew(pose.arm[1]);
	const real_t inv_mass = ends[0].inv_mass + ends[1].inv_mass;
	const Basis mass = Basis(inv_mass, 0, 0, 0, inv_mass, 0, 0, 0, inv_mass) - skew_A * ends[0].inv_inertia * skew_A - skew_B * ends[1].inv_inertia * skew_B;
	if (!(Math::abs(mass.determinant()) > SINGULAR_DETERMINANT)) {
		return Vector3();
	}
	const Vector3 speed = bodies.linear[1] + bodies.angular[1].cross(pose.arm[1]) - bodies.linear[0] - bodies.angular[0].cross(pose.arm[0]);
	const Softness &soft = in_solve.step.softness;
	return -mass.inverse().xform(soft.mass_scale * speed + soft.bias_rate * pose.separation) - soft.impulse_scale * in_held;
}

void OrblitJoint3D::_push_point(const Pose &in_pose, const Vector3 &in_impulse, Bodies &out_bodies) const {
	out_bodies.linear[0] -= ends[0].inv_mass * in_impulse;
	out_bodies.angular[0] -= ends[0].inv_inertia.xform(in_pose.arm[0].cross(in_impulse));
	out_bodies.linear[1] += ends[1].inv_mass * in_impulse;
	out_bodies.angular[1] += ends[1].inv_inertia.xform(in_pose.arm[1].cross(in_impulse));
}

void OrblitJoint3D::_solve_point(const Solve &in_solve, Vector3 &out_held, real_t in_max_length) const {
	Vector3 held = out_held + _point_impulse(in_solve, out_held);
	if (held.length_squared() > in_max_length * in_max_length) {
		held = held.normalized() * in_max_length;
	}
	_push_point(in_solve.pose, held - out_held, in_solve.bodies);
	out_held = held;
}

real_t OrblitJoint3D::_twist_of(const Quaternion &in_relative, uint32_t in_axis) {
	return 2.0 * Math::atan2(in_relative[in_axis], in_relative.w);
}

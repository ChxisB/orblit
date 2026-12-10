/**************************************************************************/
/*  body_pair_spatial.cpp                                                      */

#include "body_pair_spatial.h"

#include "collision_solver_spatial.h"
#include "space_spatial.h"

#include <cfloat> // FLT_MAX

#define MIN_VELOCITY 0.0001
#define MAX_BIAS_ROTATION (Math::PI / 8)

// The default of physics/spatial/solver/default_contact_bias. The solver's push-out rate is tuned at this value.
static constexpr real_t REFERENCE_BIAS = 0.8;

struct OrblitBodyPair3D::Candidates {
	struct Point {
		Vector3 local_A, local_B;
		Vector3 position;
		Vector3 normal;
		real_t depth = 0.0;
		int index_A = 0, index_B = 0;
	};

	enum {
		MAX_POINTS = 8,
	};

	Point points[MAX_POINTS];
	int count = 0;
	OrblitBodyPair3D *pair = nullptr;

	// A full list keeps the deepest points.
	void add(const Point &in_point) {
		if (count < MAX_POINTS) {
			points[count++] = in_point;
			return;
		}
		int shallowest = 0;
		for (int i = 1; i < count; i++) {
			if (points[i].depth < points[shallowest].depth) {
				shallowest = i;
			}
		}
		if (in_point.depth > points[shallowest].depth) {
			points[shallowest] = in_point;
		}
	}

	int deepest() const {
		int best = 0;
		for (int i = 1; i < count; i++) {
			if (points[i].depth > points[best].depth) {
				best = i;
			}
		}
		return best;
	}

	int farthest_from(int in_from) const {
		int best = in_from == 0 ? 1 : 0;
		for (int i = 0; i < count; i++) {
			if (i != in_from && points[i].position.distance_squared_to(points[in_from].position) > points[best].position.distance_squared_to(points[in_from].position)) {
				best = i;
			}
		}
		return best;
	}

	// Twice the area of the triangle a, b, p.
	real_t triangle_area(int in_a_arg, int in_b_arg, const Vector3 &in_p_arg) const {
		return (points[in_b_arg].position - points[in_a_arg].position).cross(in_p_arg - points[in_a_arg].position).length();
	}

	int widest_triangle(int in_a_arg, int in_b_arg) const {
		int best = -1;
		real_t best_area = -1.0;
		for (int i = 0; i < count; i++) {
			const real_t area = (i == in_a_arg || i == in_b_arg) ? -1.0 : triangle_area(in_a_arg, in_b_arg, points[i].position);
			if (area > best_area) {
				best_area = area;
				best = i;
			}
		}
		return best;
	}

	// The area a point adds outside the triangle, on the far side of its edge.
	real_t area_outside(const int (&in_tri)[3], const Vector3 &in_p_arg, const Vector3 &in_normal) const {
		real_t best = 0.0;
		for (int e = 0; e < 3; e++) {
			const Vector3 &a = points[in_tri[e]].position;
			const Vector3 &b = points[in_tri[(e + 1) % 3]].position;
			const Vector3 &c = points[in_tri[(e + 2) % 3]].position;
			const real_t side_c = in_normal.dot((b - a).cross(c - a));
			const real_t side_p = in_normal.dot((b - a).cross(in_p_arg - a));
			if (side_c * side_p < 0.0) {
				best = MAX(best, Math::abs(side_p));
			}
		}
		return best;
	}

	int widest_quad(const int (&in_tri)[3]) const {
		int best = -1;
		real_t best_area = -1.0;
		for (int i = 0; i < count; i++) {
			if (i == in_tri[0] || i == in_tri[1] || i == in_tri[2]) {
				continue;
			}
			const real_t area = area_outside(in_tri, points[i].position, points[in_tri[0]].normal);
			if (area > best_area) {
				best_area = area;
				best = i;
			}
		}
		return best;
	}

	// Picks at most four points: the deepest, the one farthest from it, then those that span the largest area.
	// A manifold that keeps its corners holds a stack up, and one that keeps the deepest points alone tips it.
	int reduce(int (&out_picked)[MAX_CONTACTS]) const {
		if (count <= MAX_CONTACTS) {
			for (int i = 0; i < count; i++) {
				out_picked[i] = i;
			}
			return count;
		}
		out_picked[0] = deepest();
		out_picked[1] = farthest_from(out_picked[0]);
		out_picked[2] = widest_triangle(out_picked[0], out_picked[1]);
		const int triangle[3] = { out_picked[0], out_picked[1], out_picked[2] };
		out_picked[3] = widest_quad(triangle);
		return 4;
	}
};

void OrblitBodyPair3D::_contact_added_callback(const Vector3 &in_point_A, int in_index_A, const Vector3 &in_point_B, int in_index_B, const Vector3 &normal, void *in_userdata) {
	Candidates *found = static_cast<Candidates *>(in_userdata);
	found->pair->contact_added_callback(*found, in_point_A, in_index_A, in_point_B, in_index_B);
}

void OrblitBodyPair3D::contact_added_callback(Candidates &in_found, const Vector3 &in_point_A, int in_index_A, const Vector3 &in_point_B, int in_index_B) {
	// The narrow phase pushed the point of A out by the margin. With the gap at the margin the two points meet and
	// there is no direction to read.
	const Vector3 axis = in_point_A - in_point_B;
	const real_t axis_length = axis.length();
	if (axis_length < CMP_EPSILON2 * 1000.0) {
		return;
	}

	Candidates::Point point;
	point.normal = axis / axis_length;
	point.depth = axis_length - space->get_speculative_distance();
	point.position = in_point_B;
	point.local_A = A->get_inv_transform().basis.xform(in_point_A - point.normal * space->get_speculative_distance());
	point.local_B = B->get_inv_transform().basis.xform(in_point_B - offset_B);
	point.index_A = in_index_A;
	point.index_B = in_index_B;
	in_found.add(point);
}

void OrblitBodyPair3D::add_box_contacts(Candidates &out_found, const OrblitBoxBox3D::Manifold &in_manifold) const {
	const Basis &to_A = A->get_inv_transform().basis;
	const Basis &to_B = B->get_inv_transform().basis;
	for (int i = 0; i < in_manifold.count; i++) {
		Candidates::Point point;
		point.normal = in_manifold.normal;
		point.depth = in_manifold.depth[i];
		point.position = in_manifold.on_B[i];
		point.local_A = to_A.xform(in_manifold.on_A[i]);
		point.local_B = to_B.xform(in_manifold.on_B[i] - offset_B);
		out_found.add(point);
	}
}

void OrblitBodyPair3D::merge_contacts(const Candidates &in_found) {
	int picked[MAX_CONTACTS];
	const int picked_count = in_found.reduce(picked);

	// A point near a contact of the last step takes over its impulses, so the stack keeps its warm start.
	const real_t recycle_radius = space->get_contact_recycle_radius();
	const real_t recycle_radius_sq = recycle_radius * recycle_radius;
	bool reused[MAX_CONTACTS] = {};
	PairContact merged[MAX_CONTACTS];
	const Basis &to_B = B->get_inv_transform().basis;
	// The pair's grip carries over while it stays in touch, even as its points come and go.
	if (contact_count == 0) {
		central = Friction();
	}

	for (int i = 0; i < picked_count; i++) {
		const Candidates::Point &point = in_found.points[picked[i]];
		PairContact &contact = merged[i];
		contact.index_A = point.index_A;
		contact.index_B = point.index_B;
		contact.local_A = point.local_A;
		contact.local_B = point.local_B;
		contact.normal = point.normal;
		contact.normal_B = to_B.xform(point.normal);
		contact.used = true;

		for (int j = 0; j < contact_count; j++) {
			const Contact &old = contacts[j];
			if (reused[j] || old.local_A.distance_squared_to(point.local_A) >= recycle_radius_sq || old.local_B.distance_squared_to(point.local_B) >= recycle_radius_sq) {
				continue;
			}
			reused[j] = true;
			contact.acc_normal_impulse = old.acc_normal_impulse;
			break;
		}
	}

	for (int i = 0; i < picked_count; i++) {
		contacts[i] = merged[i];
	}
	contact_count = picked_count;
}

void OrblitBodyPair3D::validate_contacts() {
	// Make sure to erase contacts that are no longer valid.
	real_t max_separation = space->get_contact_max_separation();
	real_t max_separation2 = max_separation * max_separation;

	const Basis &basis_A = A->get_transform().basis;
	const Basis &basis_B = B->get_transform().basis;

	for (int i = 0; i < contact_count; i++) {
		Contact &c = contacts[i];

		bool erase = false;
		if (!c.used) {
			// Was left behind in previous frame.
			erase = true;
		} else {
			c.used = false;

			Vector3 global_A = basis_A.xform(c.local_A);
			Vector3 global_B = basis_B.xform(c.local_B) + offset_B;
			Vector3 axis = global_A - global_B;
			real_t depth = axis.dot(c.normal);

			if (depth < -max_separation || (global_B + c.normal * depth - global_A).length_squared() > max_separation2) {
				erase = true;
			}
		}

		if (erase) {
			// Contact no longer needed, remove.
			if ((i + 1) < contact_count) {
				// Swap with the last one.
				SWAP(contacts[i], contacts[contact_count - 1]);
			}

			i--;
			contact_count--;
		}
	}
}

// `_test_ccd` prevents tunneling by slowing down a high velocity body that is about to collide so
// that next frame it will be at an appropriate location to collide (i.e. slight overlap).
// WARNING: The way velocity is adjusted down to cause a collision means the momentum will be
// weaker than it should for a bounce!
// Process: Only proceed if body A's motion is high relative to its size.
// Cast forward along motion vector to see if A is going to enter/pass B's collider next frame, only proceed if it does.
// Adjust the velocity of A down so that it will just slightly intersect the collider instead of blowing right past it.
bool OrblitBodyPair3D::_test_ccd(real_t in_step_arg, OrblitBody3D *in_A, int in_shape_A, const Transform3D &in_xform_A, OrblitBody3D *in_B, int in_shape_B, const Transform3D &in_xform_B) {
	OrblitShape3D *shape_A_ptr = in_A->get_shape(in_shape_A);

	Vector3 motion = in_A->get_linear_velocity() * in_step_arg;
	real_t mlen = motion.length();
	if (mlen < CMP_EPSILON) {
		return false;
	}

	Vector3 mnormal = motion / mlen;

	real_t min = 0.0, max = 0.0;
	shape_A_ptr->project_range(mnormal, in_xform_A, min, max);

	// Did it move enough in this direction to even attempt raycast?
	bool fast_object = mlen > (max - min) * space->get_continuous_movement_threshold();
	if (!fast_object) {
		return false; // moving slow enough that there's no chance of tunneling.
	}

	// A is moving fast enough that tunneling might occur. See if it's really about to collide.

	// Roughly predict body B's position in the next frame (ignoring collisions).
	Transform3D predicted_xform_B = in_xform_B.translated(in_B->get_linear_velocity() * in_step_arg);

	// Support points are the farthest forward points on A in the direction of the motion vector.
	// i.e. the candidate points of which one should hit B first if any collision does occur.
	static const int max_supports = 16;
	Vector3 supports_A[max_supports];
	int support_count_A;
	OrblitShape3D::FeatureType support_type_A;
	// Convert mnormal into body A's local xform because get_supports requires (and returns) local coordinates.
	shape_A_ptr->get_supports(in_xform_A.basis.xform_inv(mnormal).normalized(), max_supports, supports_A, support_count_A, support_type_A);

	// Cast a segment from each support point of A in the motion direction.
	Vector3 segment_hit_local;
	real_t segment_hit_length = FLT_MAX;
	int segment_support_idx = -1;
	for (int i = 0; i < support_count_A; i++) {
		supports_A[i] = in_xform_A.xform(supports_A[i]);

		Vector3 from = supports_A[i];
		Vector3 to = from + motion;

		Transform3D from_inv = predicted_xform_B.affine_inverse();

		// Back up 10% of the per-frame motion behind the support point and use that as the beginning of our cast.
		// At high speeds, this may mean we're actually casting from well behind the body instead of inside it, which is odd.
		// But it still works out.
		Vector3 local_from = from_inv.xform(from - motion * 0.1);
		Vector3 local_to = from_inv.xform(to);

		Vector3 rpos, rnorm;
		int fi = -1;
		if (in_B->get_shape(in_shape_B)->intersect_segment(local_from, local_to, rpos, rnorm, fi, true)) {
			real_t hit_length = local_from.distance_to(rpos);
			if (hit_length < segment_hit_length) {
				segment_support_idx = i;
				segment_hit_length = hit_length;
				segment_hit_local = rpos;
			}
		}
	}

	if (segment_support_idx == -1) {
		// There was no hit. Since the segment is the length of per-frame motion, this means the bodies will not
		// actually collide yet on next frame. We'll probably check again next frame once they're closer.
		return false;
	}

	Vector3 hitpos = predicted_xform_B.xform(segment_hit_local);

	real_t newlen = hitpos.distance_to(supports_A[segment_support_idx]);
	// Adding a share of body length to the distance between collision and support point
	// should cause body A's support point to arrive just within B's collider next frame.
	newlen += (max - min) * space->get_continuous_penetration();
	// FIXME: This doesn't always work well when colliding with a triangle face of a trimesh shape.

	in_A->set_linear_velocity((mnormal * newlen) / in_step_arg);

	return true;
}

real_t combine_bounce(OrblitBody3D *A, OrblitBody3D *B) {
	return CLAMP(A->get_bounce() + B->get_bounce(), 0, 1);
}

// A negative approach closes the pair. One slower than the threshold is at rest and does not bounce.
static _FORCE_INLINE_ real_t bounce_approach(real_t in_approach, real_t in_threshold) {
	return in_approach < -in_threshold ? in_approach : real_t(0.0);
}

real_t combine_friction(OrblitBody3D *A, OrblitBody3D *B) {
	return Math::abs(MIN(A->get_friction(), B->get_friction()));
}

// Cloth slides over a surface far more easily than the default body friction of one allows. At one a node
// stuck to a box corner and the sheet stretched half as long again around it.
static real_t combine_soft_body_friction(const OrblitBody3D *in_body) {
	constexpr real_t SOFT_BODY_FRICTION = 0.2;
	return MIN(in_body->get_friction(), SOFT_BODY_FRICTION);
}

// How fast the pair pushes an overlap apart, against the default bias. Two shapes that set their own bias settle on the
// mean. One that sets it decides alone, because the other has left it to the space.
real_t combine_bias(const OrblitSpace3D *in_space, const OrblitShape3D *in_A, const OrblitShape3D *in_B) {
	const real_t bias_A = in_A->get_custom_bias();
	const real_t bias_B = in_B->get_custom_bias();
	real_t bias = in_space->get_contact_bias();
	if (bias_A && bias_B) {
		bias = 0.5 * (bias_A + bias_B);
	} else if (bias_A || bias_B) {
		bias = bias_A + bias_B;
	}
	return bias / REFERENCE_BIAS;
}

bool OrblitBodyPair3D::_is_turn_near(const Basis &in_from, const Basis &in_to) const {
	real_t turn = 0.0;
	real_t size = 0.0;
	for (int i = 0; i < 3; i++) {
		turn += (in_to.rows[i] - in_from.rows[i]).length_squared();
		size += in_from.rows[i].length_squared();
	}
	return turn <= space->get_contact_cache_turn() * size;
}

bool OrblitBodyPair3D::_is_cache_fresh() const {
	if (!cache_valid || cached_version_A != A->get_shape_version() || cached_version_B != B->get_shape_version()) {
		return false;
	}
	// In world units, so a scaled body does not stretch the limit.
	if ((offset_B - A->get_transform().basis.xform(cached_offset)).length_squared() > space->get_contact_cache_travel_squared()) {
		return false;
	}
	return _is_turn_near(cached_turn, A->get_inv_transform().basis * B->get_transform().basis);
}

void OrblitBodyPair3D::_turn_normals() {
	const Basis &basis_B = B->get_transform().basis;
	for (int i = 0; i < contact_count; i++) {
		contacts[i].normal = basis_B.xform(contacts[i].normal_B);
	}
}

void OrblitBodyPair3D::find_contacts() {
	cache_valid = true;
	cached_offset = A->get_inv_transform().basis.xform(offset_B);
	cached_turn = A->get_inv_transform().basis * B->get_transform().basis;
	cached_version_A = A->get_shape_version();
	cached_version_B = B->get_shape_version();

	validate_contacts();

	// The broadphase pairs fat boxes, so most pairs in a pile are near but apart. The shapes' own boxes rule those
	// out for a fraction of the shape test.
	if (!A->get_shape_aabb(shape_A).grow(space->get_speculative_distance()).intersects(B->get_shape_aabb(shape_B))) {
		collided = false;
		return;
	}

	const Vector3 &offset_A = A->get_transform().get_origin();
	Transform3D xform_Au = Transform3D(A->get_transform().basis, Vector3());
	Transform3D xform_A = xform_Au * A->get_shape_transform(shape_A);

	Transform3D xform_Bu = B->get_transform();
	xform_Bu.origin -= offset_A;
	Transform3D xform_B = xform_Bu * B->get_shape_transform(shape_B);

	OrblitShape3D *shape_A_ptr = A->get_shape(shape_A);
	OrblitShape3D *shape_B_ptr = B->get_shape(shape_B);

	Candidates found;
	found.pair = this;
	bool solved = false;
	if (shape_A_ptr->get_type() == PS3DE::SHAPE_BOX && shape_B_ptr->get_type() == PS3DE::SHAPE_BOX) {
		const OrblitBoxBox3D::Box box_A(xform_A, static_cast<OrblitBoxShape3D *>(shape_A_ptr)->get_half_extents());
		const OrblitBoxBox3D::Box box_B(xform_B, static_cast<OrblitBoxShape3D *>(shape_B_ptr)->get_half_extents());
		solved = box_A.is_orthogonal() && box_B.is_orthogonal();
		if (solved) {
			OrblitBoxBox3D::Manifold manifold;
			OrblitBoxBox3D::collide(box_A, box_B, space->get_speculative_distance(), box_separating_axis, manifold);
			collided = manifold.touching;
			add_box_contacts(found, manifold);
		}
	}
	if (!solved) {
		collided = OrblitCollisionSolver3D::solve_static(shape_A_ptr, xform_A, shape_B_ptr, xform_B, _contact_added_callback, &found, &sep_axis, space->get_speculative_distance(), 0.0);
	}
	if (found.count > 0) {
		merge_contacts(found);
	}
}

bool OrblitBodyPair3D::setup(real_t in_step_arg) {
	check_ccd = false;

	if (!A->interacts_with(B) || A->has_exception(B->get_self()) || B->has_exception(A->get_self())) {
		collided = false;
		cache_valid = false;
		return false;
	}

	collide_A = (A->get_mode() > PS3DE::BODY_MODE_KINEMATIC) && A->collides_with(B);
	collide_B = (B->get_mode() > PS3DE::BODY_MODE_KINEMATIC) && B->collides_with(A);

	report_contacts_only = false;
	if (!collide_A && !collide_B) {
		if ((A->get_max_contacts_reported() > 0) || (B->get_max_contacts_reported() > 0)) {
			report_contacts_only = true;
		} else {
			collided = false;
			cache_valid = false;
			return false;
		}
	}

	offset_B = B->get_transform().get_origin() - A->get_transform().get_origin();

	if (_is_cache_fresh()) {
		_turn_normals();
	} else {
		find_contacts();
	}

	if (!collided) {
		check_ccd = (A->is_continuous_collision_detection_enabled() && collide_A) || (B->is_continuous_collision_detection_enabled() && collide_B);
		set_pre_solve_needed(check_ccd);
		return check_ccd;
	}

	prepare_contacts();
	prepare_response(in_step_arg);

	bool drawn = false;
#ifdef DEBUG_ENABLED
	drawn = space->is_debugging_contacts();
#endif
	set_pre_solve_needed(drawn || report_contacts_only || A->can_report_contacts() || B->can_report_contacts());
	return true;
}

void OrblitBodyPair3D::build_row(Row &out_row_arg, const Vector3 &in_direction, const Vector3 &in_rA, const Vector3 &in_rB) const {
	out_row_arg.direction = in_direction;
	out_row_arg.arm_A = in_rA.cross(in_direction);
	out_row_arg.arm_B = in_rB.cross(in_direction);
	out_row_arg.spin_A = collide_A ? A->get_inv_inertia_tensor().xform(out_row_arg.arm_A) : Vector3();
	out_row_arg.spin_B = collide_B ? B->get_inv_inertia_tensor().xform(out_row_arg.arm_B) : Vector3();
	out_row_arg.mass = 1.0 / (inv_mass_A + inv_mass_B + out_row_arg.arm_A.dot(out_row_arg.spin_A) + out_row_arg.arm_B.dot(out_row_arg.spin_B));
}

void OrblitBodyPair3D::build_friction(const Vector3 &in_normal, const Vector3 &in_rA, const Vector3 &in_rB) {
	// Any two directions across the normal do. Cross with the axis the normal leans on least, so the result never
	// collapses.
	const Vector3 &n = in_normal;
	const Vector3 least_axis = Math::abs(n.x) <= Math::abs(n.y) && Math::abs(n.x) <= Math::abs(n.z) ? Vector3(1, 0, 0) : (Math::abs(n.y) <= Math::abs(n.z) ? Vector3(0, 1, 0) : Vector3(0, 0, 1));
	const Vector3 tangent_0 = n.cross(least_axis).normalized();
	Row &row_0 = central.tangents[0];
	Row &row_1 = central.tangents[1];
	build_row(row_0, tangent_0, in_rA, in_rB);
	build_row(row_1, n.cross(tangent_0), in_rA, in_rB);

	// A push along one tangent also turns the bodies, which moves the point along the other. Invert the 2x2 the
	// two make together so one solve stops both.
	const real_t k_00 = 1.0 / row_0.mass;
	const real_t k_11 = 1.0 / row_1.mass;
	const real_t k_01 = row_0.arm_A.dot(row_1.spin_A) + row_0.arm_B.dot(row_1.spin_B);
	const real_t det = k_00 * k_11 - k_01 * k_01;
	const real_t inv_det = det > 0.0 ? 1.0 / det : 0.0;
	central.mass[0] = k_11 * inv_det;
	central.mass[1] = -k_01 * inv_det;
	central.mass[2] = k_00 * inv_det;

	Row &twist = central.twist;
	twist.direction = Vector3();
	twist.arm_A = n;
	twist.arm_B = n;
	twist.spin_A = collide_A ? A->get_inv_inertia_tensor().xform(n) : Vector3();
	twist.spin_B = collide_B ? B->get_inv_inertia_tensor().xform(n) : Vector3();
	const real_t k_twist = n.dot(twist.spin_A) + n.dot(twist.spin_B);
	twist.mass = k_twist > 0.0 ? 1.0 / k_twist : 0.0;
}

Vector3 OrblitBodyPair3D::get_friction_impulse() const {
	return central.tangents[0].direction * central.acc[0] + central.tangents[1].direction * central.acc[1];
}

void OrblitBodyPair3D::prepare_contacts() {
	inv_mass_A = collide_A ? A->get_inv_mass() : 0.0;
	inv_mass_B = collide_B ? B->get_inv_mass() : 0.0;
	friction = combine_friction(A, B);
	push_scale = combine_bias(space, A->get_shape(shape_A), B->get_shape(shape_B));

	const Basis &basis_A = A->get_transform().basis;
	const Basis &basis_B = B->get_transform().basis;
	Vector3 normal, centre_A, centre_B;
	real_t weight_sum = 0.0;

	for (int i = 0; i < contact_count; i++) {
		PairContact &c = contacts[i];

		const Vector3 global_A = basis_A.xform(c.local_A);
		const Vector3 global_B = basis_B.xform(c.local_B) + offset_B;

		c.depth = (global_A - global_B).dot(c.normal);
		c.rA = global_A - A->get_center_of_mass();
		c.rB = global_B - B->get_center_of_mass() - offset_B;

		if (report_contacts_only) {
			continue;
		}

		build_row(c.normal_row, c.normal, c.rA, c.rB);

		// A point near the edge of the speculative band barely grips, so it barely moves the center. box3d weighs
		// its points the same way.
		const real_t weight = CLAMP(2.0 + c.depth / space->get_speculative_distance(), 1e-10, 1.0);
		normal += c.normal * weight;
		centre_A += c.rA * weight;
		centre_B += c.rB * weight;
		weight_sum += weight;
	}

	if (weight_sum == 0.0) {
		return;
	}

	centre_A /= weight_sum;
	centre_B /= weight_sum;
	for (int i = 0; i < contact_count; i++) {
		contacts[i].lever = contacts[i].rA.distance_to(centre_A);
	}

	// The grip of the last step came in another pair of tangents. Project it on these, which also drops what
	// leaked along the normal.
	const Vector3 old_impulse = get_friction_impulse();
	build_friction(normal.normalized(), centre_A, centre_B);
	central.acc[0] = old_impulse.dot(central.tangents[0].direction);
	central.acc[1] = old_impulse.dot(central.tangents[1].direction);
}

void OrblitBodyPair3D::prepare_response(real_t in_step_arg) {
	const real_t inv_dt = 1.0 / in_step_arg;

	real_t total_normal = 0.0;
	for (int i = 0; i < contact_count; i++) {
		total_normal += contacts[i].acc_normal_impulse;
	}
	// Each contact reports the share of the pair's grip its normal impulse carries.
	const Vector3 friction_share = total_normal > 0.0 ? get_friction_impulse() / total_normal : Vector3();
	const real_t bounce = combine_bounce(A, B);

	for (int i = 0; i < contact_count; i++) {
		PairContact &c = contacts[i];
		c.acc_impulse = -(c.normal + friction_share) * c.acc_normal_impulse;

		c.bounce = bounce;
		real_t approach = 0.0;
		if (bounce) {
			const Vector3 crA = A->get_prev_angular_velocity().cross(c.rA);
			const Vector3 crB = B->get_prev_angular_velocity().cross(c.rB);
			const Vector3 dv = B->get_prev_linear_velocity() + crB - A->get_prev_linear_velocity() - crA;
			approach = bounce_approach(dv.dot(c.normal), space->get_bounce_threshold());
			c.bounce = bounce * approach;
		}

		if (c.depth < 0.0) {
			// Not touching yet. Close the gap this step but no further, unless the pair arrives fast enough to bounce.
			const real_t gap_speed = -c.depth * inv_dt;
			if (approach > -gap_speed) {
				c.bounce = gap_speed;
			}
		}
	}
}

bool OrblitBodyPair3D::pre_solve(real_t in_step_arg) {
	if (!collided) {
		if (check_ccd) {
			const Vector3 &offset_A = A->get_transform().get_origin();
			Transform3D xform_Au = Transform3D(A->get_transform().basis, Vector3());
			Transform3D xform_A = xform_Au * A->get_shape_transform(shape_A);

			Transform3D xform_Bu = B->get_transform();
			xform_Bu.origin -= offset_A;
			Transform3D xform_B = xform_Bu * B->get_shape_transform(shape_B);

			if (A->is_continuous_collision_detection_enabled() && collide_A) {
				_test_ccd(in_step_arg, A, shape_A, xform_A, B, shape_B, xform_B);
			}

			if (B->is_continuous_collision_detection_enabled() && collide_B) {
				_test_ccd(in_step_arg, B, shape_B, xform_B, A, shape_A, xform_A);
			}
		}

		return false;
	}

	const Vector3 &offset_A = A->get_transform().get_origin();
	bool do_process = false;

	for (int i = 0; i < contact_count; i++) {
		const PairContact &c = contacts[i];
		const real_t depth = c.depth;

		if (depth <= 0.0 && report_contacts_only) {
			continue;
		}

		const Vector3 global_A = c.rA + A->get_center_of_mass();
		const Vector3 global_B = c.rB + B->get_center_of_mass() + offset_B;

#ifdef DEBUG_ENABLED
		if (space->is_debugging_contacts()) {
			space->add_debug_contact(global_A + offset_A);
			space->add_debug_contact(global_B + offset_A);
		}
#endif

		if (depth > 0.0 && (A->can_report_contacts() || B->can_report_contacts())) {
			Vector3 crB = B->get_angular_velocity().cross(c.rB) + B->get_linear_velocity();
			Vector3 crA = A->get_angular_velocity().cross(c.rA) + A->get_linear_velocity();

			if (A->can_report_contacts()) {
				A->add_contact(global_A + offset_A, -c.normal, depth, shape_A, crA, global_B + offset_A, shape_B, B->get_instance_id(), B->get_self(), crB, c.acc_impulse);
			}

			if (B->can_report_contacts()) {
				B->add_contact(global_B + offset_A, c.normal, depth, shape_B, crB, global_A + offset_A, shape_A, A->get_instance_id(), A->get_self(), crA, -c.acc_impulse);
			}
		}

		if (report_contacts_only) {
			collided = false;
			continue;
		}

		do_process = true;
	}

	return do_process;
}

void OrblitBodyPair3D::write_contacts(OrblitContactSolver3D::Pair &out_pair) const {
	out_pair.inv_mass_A = inv_mass_A;
	out_pair.inv_mass_B = inv_mass_B;
	out_pair.friction = friction;
	out_pair.push_scale = float(push_scale);
	out_pair.point_count = contact_count;
	out_pair.central = central;

	for (int i = 0; i < contact_count; i++) {
		const PairContact &c = contacts[i];
		OrblitContactSolver3D::Point &p = out_pair.points[i];
		p.normal = c.normal_row;
		p.lever = c.lever;
		p.separation = -c.depth;
		// The soft step closes a gap from the separation. A positive bounce here is the gap speed for the split
		// impulse solve.
		p.bounce = MIN(c.bounce, real_t(0.0));
		p.acc_normal = c.acc_normal_impulse;
	}
}

void OrblitBodyPair3D::read_contacts(const OrblitContactSolver3D::Pair &in_pair) {
	central.acc[0] = in_pair.central.acc[0];
	central.acc[1] = in_pair.central.acc[1];
	central.acc_twist = in_pair.central.acc_twist;
	for (int i = 0; i < contact_count; i++) {
		contacts[i].acc_normal_impulse = in_pair.points[i].acc_normal;
	}
}

OrblitBodyPair3D::OrblitBodyPair3D(OrblitBody3D *in_A, int in_shape_A, OrblitBody3D *in_B, int in_shape_B) :
		OrblitBodyContact3D(_arr, 2) {
	A = in_A;
	B = in_B;
	shape_A = in_shape_A;
	shape_B = in_shape_B;
	space = A->get_space();
	A->add_constraint(this);
	B->add_constraint(this);
}

OrblitBodyPair3D::~OrblitBodyPair3D() {
	A->remove_constraint(this);
	B->remove_constraint(this);
}

void OrblitBodySoftBodyPair3D::_contact_added_callback(const Vector3 &in_point_A, int in_index_A, const Vector3 &in_point_B, int in_index_B, const Vector3 &normal, void *in_userdata) {
	OrblitBodySoftBodyPair3D *pair = static_cast<OrblitBodySoftBodyPair3D *>(in_userdata);
	pair->contact_added_callback(in_point_A, in_index_A, in_point_B, in_index_B, normal);
}

void OrblitBodySoftBodyPair3D::contact_added_callback(const Vector3 &in_point_A, int in_index_A, const Vector3 &in_point_B, int in_index_B, const Vector3 &normal) {
	Vector3 local_A = body->get_inv_transform().xform(in_point_A);
	Vector3 local_B = in_point_B - soft_body->get_node_position(in_index_B);

	Contact contact;
	contact.index_A = in_index_A;
	contact.index_B = in_index_B;
	contact.local_A = local_A;
	contact.local_B = local_B;
	contact.normal = (normal.dot((in_point_A - in_point_B)) < 0 ? -normal : normal);
	contact.used = true;

	// Attempt to determine if the contact will be reused.
	real_t contact_recycle_radius = space->get_contact_recycle_radius();

	uint32_t contact_count = contacts.size();
	for (uint32_t contact_index = 0; contact_index < contact_count; ++contact_index) {
		Contact &c = contacts[contact_index];
		if (c.index_B == in_index_B) {
			if (c.local_A.distance_squared_to(local_A) < (contact_recycle_radius * contact_recycle_radius) &&
					c.local_B.distance_squared_to(local_B) < (contact_recycle_radius * contact_recycle_radius)) {
				contact.acc_normal_impulse = c.acc_normal_impulse;
				contact.acc_bias_impulse = c.acc_bias_impulse;
				contact.acc_bias_impulse_center_of_mass = c.acc_bias_impulse_center_of_mass;
				contact.acc_tangent_impulse = c.acc_tangent_impulse;
			}
			c = contact;
			return;
		}
	}

	contacts.push_back(contact);
}

void OrblitBodySoftBodyPair3D::validate_contacts() {
	// Make sure to erase contacts that are no longer valid.
	real_t max_separation = space->get_contact_max_separation();
	real_t max_separation2 = max_separation * max_separation;

	const Transform3D &transform_A = body->get_transform();

	uint32_t contact_count = contacts.size();
	for (uint32_t contact_index = 0; contact_index < contact_count; ++contact_index) {
		Contact &c = contacts[contact_index];

		bool erase = false;
		if (!c.used) {
			// Was left behind in previous frame.
			erase = true;
		} else {
			c.used = false;

			Vector3 global_A = transform_A.xform(c.local_A);
			Vector3 global_B = soft_body->get_node_position(c.index_B) + c.local_B;
			Vector3 axis = global_A - global_B;
			real_t depth = axis.dot(c.normal);

			if (depth < -max_separation || (global_B + c.normal * depth - global_A).length_squared() > max_separation2) {
				erase = true;
			}
		}

		if (erase) {
			// Contact no longer needed, remove.
			if ((contact_index + 1) < contact_count) {
				// Swap with the last one.
				SWAP(c, contacts[contact_count - 1]);
			}

			contact_index--;
			contact_count--;
		}
	}

	contacts.resize(contact_count);
}

bool OrblitBodySoftBodyPair3D::setup(real_t in_step_arg) {
	if (!body->interacts_with(soft_body) || body->has_exception(soft_body->get_self()) || soft_body->has_exception(body->get_self())) {
		collided = false;
		return false;
	}

	body_collides = (body->get_mode() > PS3DE::BODY_MODE_KINEMATIC) && body->collides_with(soft_body);
	soft_body_collides = soft_body->collides_with(body);

	if (!body_collides && !soft_body_collides) {
		if (body->get_max_contacts_reported() > 0) {
			report_contacts_only = true;
		} else {
			collided = false;
			return false;
		}
	}

	const Transform3D &xform_Au = body->get_transform();
	Transform3D xform_A = xform_Au * body->get_shape_transform(body_shape);

	Transform3D xform_Bu = soft_body->get_transform();
	Transform3D xform_B = xform_Bu * soft_body->get_shape_transform(0);

	validate_contacts();

	OrblitShape3D *shape_A_ptr = body->get_shape(body_shape);
	OrblitShape3D *shape_B_ptr = soft_body->get_shape(0);

	collided = OrblitCollisionSolver3D::solve_static(shape_A_ptr, xform_A, shape_B_ptr, xform_B, _contact_added_callback, this, &sep_axis);

	return collided;
}

bool OrblitBodySoftBodyPair3D::pre_solve(real_t in_step_arg) {
	if (!collided) {
		return false;
	}

	real_t max_penetration = space->get_contact_max_allowed_penetration();

	real_t bias = space->get_contact_bias();

	OrblitShape3D *shape_A_ptr = body->get_shape(body_shape);

	if (shape_A_ptr->get_custom_bias()) {
		bias = shape_A_ptr->get_custom_bias();
	}

	real_t inv_dt = 1.0 / in_step_arg;

	bool do_process = false;

	const Transform3D &transform_A = body->get_transform();

	Basis zero_basis;
	zero_basis.set_zero();

	const Basis &body_inv_inertia_tensor = body_collides ? body->get_inv_inertia_tensor() : zero_basis;

	real_t body_inv_mass = body_collides ? body->get_inv_mass() : 0.0;

	uint32_t contact_count = contacts.size();
	for (uint32_t contact_index = 0; contact_index < contact_count; ++contact_index) {
		Contact &c = contacts[contact_index];
		c.active = false;

		real_t node_inv_mass = soft_body_collides ? soft_body->get_node_inv_mass(c.index_B) : 0.0;
		if ((node_inv_mass == 0.0) && (body_inv_mass == 0.0)) {
			continue;
		}

		Vector3 global_A = transform_A.xform(c.local_A);
		Vector3 global_B = soft_body->get_node_position(c.index_B) + c.local_B;
		Vector3 axis = global_A - global_B;
		real_t depth = axis.dot(c.normal);

		// The soft body keeps the node out of this surface in every substep, so a node that
		// moves into it after this point is still stopped. A body that moves gets no push back
		// from that, so it keeps the impulse contact below.
		if (soft_body_collides && body_inv_mass == 0.0) {
			soft_body->add_node_plane(c.index_B, c.normal, (global_A - c.local_B).dot(c.normal), combine_soft_body_friction(body));
		}

		if (depth <= 0.0) {
			continue;
		}

#ifdef DEBUG_ENABLED
		if (space->is_debugging_contacts()) {
			space->add_debug_contact(global_A);
			space->add_debug_contact(global_B);
		}
#endif

		c.rA = global_A - transform_A.origin - body->get_center_of_mass();
		c.rB = global_B;

		// Precompute normal mass, tangent mass, and bias.
		Vector3 inertia_A = body_inv_inertia_tensor.xform(c.rA.cross(c.normal));
		real_t kNormal = body_inv_mass + node_inv_mass;
		kNormal += c.normal.dot(inertia_A.cross(c.rA));
		c.mass_normal = 1.0f / kNormal;

		c.bias = -bias * inv_dt * MIN(0.0f, -depth + max_penetration);
		c.depth = depth;

		Vector3 j_vec = c.normal * c.acc_normal_impulse + c.acc_tangent_impulse;
		if (body_collides) {
			body->apply_impulse(-j_vec, c.rA + body->get_center_of_mass());
		}
		if (soft_body_collides) {
			soft_body->apply_node_impulse(c.index_B, j_vec);
		}
		c.acc_impulse -= j_vec;

		if (body->can_report_contacts()) {
			Vector3 crA = body->get_angular_velocity().cross(c.rA) + body->get_linear_velocity();
			Vector3 crB = soft_body->get_node_velocity(c.index_B);
			body->add_contact(global_A, -c.normal, depth, body_shape, crA, global_B, 0, soft_body->get_instance_id(), soft_body->get_self(), crB, c.acc_impulse);
		}
		if (report_contacts_only) {
			collided = false;
			continue;
		}

		c.active = true;
		do_process = true;

		if (body_collides) {
			body->set_active(true);
		}

		c.bounce = body->get_bounce();

		if (c.bounce) {
			Vector3 crA = body->get_angular_velocity().cross(c.rA);
			Vector3 dv = soft_body->get_node_velocity(c.index_B) - body->get_linear_velocity() - crA;

			// Normal impulse.
			c.bounce = c.bounce * bounce_approach(dv.dot(c.normal), space->get_bounce_threshold());
		}
	}

	return do_process;
}

void OrblitBodySoftBodyPair3D::solve(real_t in_step_arg) {
	if (!collided) {
		return;
	}

	const real_t max_bias_av = MAX_BIAS_ROTATION / in_step_arg;

	Basis zero_basis;
	zero_basis.set_zero();

	const Basis &body_inv_inertia_tensor = body_collides ? body->get_inv_inertia_tensor() : zero_basis;

	real_t body_inv_mass = body_collides ? body->get_inv_mass() : 0.0;

	uint32_t contact_count = contacts.size();
	for (uint32_t contact_index = 0; contact_index < contact_count; ++contact_index) {
		Contact &c = contacts[contact_index];
		if (!c.active) {
			continue;
		}

		c.active = false;

		real_t node_inv_mass = soft_body_collides ? soft_body->get_node_inv_mass(c.index_B) : 0.0;

		// Bias impulse.
		Vector3 crbA = body->get_biased_angular_velocity().cross(c.rA);
		Vector3 dbv = soft_body->get_node_biased_velocity(c.index_B) - body->get_biased_linear_velocity() - crbA;

		real_t vbn = dbv.dot(c.normal);

		if (Math::abs(-vbn + c.bias) > MIN_VELOCITY) {
			real_t jbn = (-vbn + c.bias) * c.mass_normal;
			real_t jbnOld = c.acc_bias_impulse;
			c.acc_bias_impulse = MAX(jbnOld + jbn, 0.0f);

			Vector3 jb = c.normal * (c.acc_bias_impulse - jbnOld);

			if (body_collides) {
				body->apply_bias_impulse(-jb, c.rA + body->get_center_of_mass(), max_bias_av);
			}
			if (soft_body_collides) {
				soft_body->apply_node_bias_impulse(c.index_B, jb);
			}

			crbA = body->get_biased_angular_velocity().cross(c.rA);
			dbv = soft_body->get_node_biased_velocity(c.index_B) - body->get_biased_linear_velocity() - crbA;

			vbn = dbv.dot(c.normal);

			if (Math::abs(-vbn + c.bias) > MIN_VELOCITY) {
				real_t jbn_com = (-vbn + c.bias) / (body_inv_mass + node_inv_mass);
				real_t jbnOld_com = c.acc_bias_impulse_center_of_mass;
				c.acc_bias_impulse_center_of_mass = MAX(jbnOld_com + jbn_com, 0.0f);

				Vector3 jb_com = c.normal * (c.acc_bias_impulse_center_of_mass - jbnOld_com);

				if (body_collides) {
					body->apply_bias_impulse(-jb_com, body->get_center_of_mass(), 0.0f);
				}
				if (soft_body_collides) {
					soft_body->apply_node_bias_impulse(c.index_B, jb_com);
				}
			}

			c.active = true;
		}

		Vector3 crA = body->get_angular_velocity().cross(c.rA);
		Vector3 dv = soft_body->get_node_velocity(c.index_B) - body->get_linear_velocity() - crA;

		// Normal impulse.
		real_t vn = dv.dot(c.normal);

		if (Math::abs(vn) > MIN_VELOCITY) {
			real_t jn = -(c.bounce + vn) * c.mass_normal;
			real_t jnOld = c.acc_normal_impulse;
			c.acc_normal_impulse = MAX(jnOld + jn, 0.0f);

			Vector3 j = c.normal * (c.acc_normal_impulse - jnOld);

			if (body_collides) {
				body->apply_impulse(-j, c.rA + body->get_center_of_mass());
			}
			if (soft_body_collides) {
				soft_body->apply_node_impulse(c.index_B, j);
			}
			c.acc_impulse -= j;

			c.active = true;
		}

		// Friction impulse.
		real_t friction = combine_soft_body_friction(body);

		Vector3 lvA = body->get_linear_velocity() + body->get_angular_velocity().cross(c.rA);
		Vector3 lvB = soft_body->get_node_velocity(c.index_B);
		Vector3 dtv = lvB - lvA;

		real_t tn = c.normal.dot(dtv);

		// Tangential velocity.
		Vector3 tv = dtv - c.normal * tn;
		real_t tvl = tv.length();

		if (tvl > MIN_VELOCITY) {
			tv /= tvl;

			Vector3 temp1 = body_inv_inertia_tensor.xform(c.rA.cross(tv));

			real_t t = -tvl / (body_inv_mass + node_inv_mass + tv.dot(temp1.cross(c.rA)));

			Vector3 jt = t * tv;

			Vector3 jtOld = c.acc_tangent_impulse;
			c.acc_tangent_impulse += jt;

			real_t fi_len = c.acc_tangent_impulse.length();
			real_t jtMax = c.acc_normal_impulse * friction;

			if (fi_len > CMP_EPSILON && fi_len > jtMax) {
				c.acc_tangent_impulse *= jtMax / fi_len;
			}

			jt = c.acc_tangent_impulse - jtOld;

			if (body_collides) {
				body->apply_impulse(-jt, c.rA + body->get_center_of_mass());
			}
			if (soft_body_collides) {
				soft_body->apply_node_impulse(c.index_B, jt);
			}
			c.acc_impulse -= jt;

			c.active = true;
		}
	}
}

OrblitBodySoftBodyPair3D::OrblitBodySoftBodyPair3D(OrblitBody3D *in_A, int in_shape_A, OrblitSoftBody3D *in_B) :
		OrblitBodyContact3D(&body, 1) {
	body = in_A;
	soft_body = in_B;
	body_shape = in_shape_A;
	space = in_A->get_space();
	body->add_constraint(this);
	soft_body->add_constraint(this);
}

OrblitBodySoftBodyPair3D::~OrblitBodySoftBodyPair3D() {
	body->remove_constraint(this);
	soft_body->remove_constraint(this);
}

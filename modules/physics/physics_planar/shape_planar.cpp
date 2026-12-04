/**************************************************************************/
/*  shape_planar.cpp                                                          */

#include "shape_planar.h"

#include "core/containers/sort_array.h"
#include "core/math/geometry_planar.h"
#include "core/variant/variant.h"

void OrblitShape2D::configure(const Rect2 &in_aabb_arg) {
	aabb = in_aabb_arg;
	configured = true;
	for (const KeyValue<OrblitShapeOwner2D *, int> &E : owners) {
		E.key->_shape_changed();
	}
}

Vector2 OrblitShape2D::get_support(const Vector2 &in_normal) const {
	Vector2 res[2];
	int amnt;
	get_supports(in_normal, res, amnt);
	return res[0];
}

void OrblitShape2D::add_owner(OrblitShapeOwner2D *in_owner) {
	HashMap<OrblitShapeOwner2D *, int>::Iterator E = owners.find(in_owner);
	if (E) {
		E->value++;
	} else {
		owners[in_owner] = 1;
	}
}

void OrblitShape2D::remove_owner(OrblitShapeOwner2D *in_owner) {
	HashMap<OrblitShapeOwner2D *, int>::Iterator E = owners.find(in_owner);
	RETURN_IF(!E);
	E->value--;
	if (E->value == 0) {
		owners.remove(E);
	}
}

bool OrblitShape2D::is_owner(OrblitShapeOwner2D *in_owner) const {
	return owners.has(in_owner);
}

const HashMap<OrblitShapeOwner2D *, int> &OrblitShape2D::get_owners() const {
	return owners;
}

OrblitShape2D::~OrblitShape2D() {
	RETURN_IF(owners.size());
}

/*********************************************************/
/*********************************************************/
/*********************************************************/

void OrblitWorldBoundaryShape2D::get_supports(const Vector2 &in_normal, Vector2 *out_supports, int &out_amount) const {
	out_amount = 0;
}

bool OrblitWorldBoundaryShape2D::contains_point(const Vector2 &in_point) const {
	return normal.dot(in_point) < d;
}

bool OrblitWorldBoundaryShape2D::intersect_segment(const Vector2 &in_begin, const Vector2 &in_end_arg, Vector2 &out_point, Vector2 &out_normal) const {
	Vector2 segment = in_begin - in_end_arg;
	real_t den = normal.dot(segment);

	//printf("den is %i\n",den);
	if (Math::abs(den) <= CMP_EPSILON) {
		return false;
	}

	real_t dist = (normal.dot(in_begin) - d) / den;
	//printf("dist is %i\n",dist);

	if (dist < -CMP_EPSILON || dist > (1.0 + CMP_EPSILON)) {
		return false;
	}

	out_point = in_begin + segment * -dist;
	out_normal = normal;

	return true;
}

real_t OrblitWorldBoundaryShape2D::get_moment_of_inertia(real_t in_mass, const Size2 &in_scale) const {
	return 0;
}

void OrblitWorldBoundaryShape2D::set_data(const Variant &in_data_arg) {
	RETURN_IF(in_data_arg.get_type() != Variant::ARRAY);
	Array arr = in_data_arg;
	RETURN_IF(arr.size() != 2);
	normal = arr[0];
	d = arr[1];
	configure(Rect2(Vector2(-1e15, -1e15), Vector2(1e15 * 2, 1e15 * 2)));
}

Variant OrblitWorldBoundaryShape2D::get_data() const {
	Array arr;
	arr.resize(2);
	arr[0] = normal;
	arr[1] = d;
	return arr;
}

/*********************************************************/
/*********************************************************/
/*********************************************************/

void OrblitSeparationRayShape2D::get_supports(const Vector2 &in_normal, Vector2 *out_supports, int &out_amount) const {
	out_amount = 1;

	if (in_normal.y > 0) {
		*out_supports = Vector2(0, length);
	} else {
		*out_supports = Vector2();
	}
}

bool OrblitSeparationRayShape2D::contains_point(const Vector2 &in_point) const {
	return false;
}

bool OrblitSeparationRayShape2D::intersect_segment(const Vector2 &in_begin, const Vector2 &in_end_arg, Vector2 &out_point, Vector2 &out_normal) const {
	return false; //rays can't be intersected
}

real_t OrblitSeparationRayShape2D::get_moment_of_inertia(real_t in_mass, const Size2 &in_scale) const {
	return 0; //rays are mass-less
}

void OrblitSeparationRayShape2D::set_data(const Variant &in_data_arg) {
	Dictionary d = in_data_arg;
	length = d["length"];
	slide_on_slope = d["slide_on_slope"];
	configure(Rect2(0, 0, 0.001, length));
}

Variant OrblitSeparationRayShape2D::get_data() const {
	Dictionary d;
	d["length"] = length;
	d["slide_on_slope"] = slide_on_slope;
	return d;
}

/*********************************************************/
/*********************************************************/
/*********************************************************/

void OrblitSegmentShape2D::get_supports(const Vector2 &in_normal, Vector2 *out_supports, int &out_amount) const {
	if (Math::abs(in_normal.dot(n)) > segment_is_valid_support_threshold) {
		out_supports[0] = a;
		out_supports[1] = b;
		out_amount = 2;
		return;
	}

	real_t dp = in_normal.dot(b - a);
	if (dp > 0) {
		*out_supports = b;
	} else {
		*out_supports = a;
	}
	out_amount = 1;
}

bool OrblitSegmentShape2D::contains_point(const Vector2 &in_point) const {
	return false;
}

bool OrblitSegmentShape2D::intersect_segment(const Vector2 &in_begin, const Vector2 &in_end_arg, Vector2 &out_point, Vector2 &out_normal) const {
	if (!Geometry2D::segment_intersects_segment(in_begin, in_end_arg, a, b, &out_point)) {
		return false;
	}

	if (n.dot(in_begin) > n.dot(a)) {
		out_normal = n;
	} else {
		out_normal = -n;
	}

	return true;
}

real_t OrblitSegmentShape2D::get_moment_of_inertia(real_t in_mass, const Size2 &in_scale) const {
	return in_mass * ((a * in_scale).distance_squared_to(b * in_scale)) / 12;
}

void OrblitSegmentShape2D::set_data(const Variant &in_data_arg) {
	RETURN_IF(in_data_arg.get_type() != Variant::RECT2);

	Rect2 r = in_data_arg;
	a = r.position;
	b = r.size;
	n = (b - a).orthogonal();

	Rect2 aabb_new;
	aabb_new.position = a;
	aabb_new.expand_to(b);
	if (aabb_new.size.x == 0) {
		aabb_new.size.x = 0.001;
	}
	if (aabb_new.size.y == 0) {
		aabb_new.size.y = 0.001;
	}
	configure(aabb_new);
}

Variant OrblitSegmentShape2D::get_data() const {
	Rect2 r;
	r.position = a;
	r.size = b;
	return r;
}

/*********************************************************/
/*********************************************************/
/*********************************************************/

void OrblitCircleShape2D::get_supports(const Vector2 &in_normal, Vector2 *out_supports, int &out_amount) const {
	out_amount = 1;
	*out_supports = in_normal * radius;
}

bool OrblitCircleShape2D::contains_point(const Vector2 &in_point) const {
	return in_point.length_squared() < radius * radius;
}

bool OrblitCircleShape2D::intersect_segment(const Vector2 &in_begin, const Vector2 &in_end_arg, Vector2 &out_point, Vector2 &out_normal) const {
	Vector2 line_vec = in_end_arg - in_begin;

	real_t a, b, c;

	a = line_vec.dot(line_vec);
	b = 2 * in_begin.dot(line_vec);
	c = in_begin.dot(in_begin) - radius * radius;

	real_t sqrtterm = b * b - 4 * a * c;

	if (sqrtterm < 0) {
		return false;
	}
	sqrtterm = Math::sqrt(sqrtterm);
	real_t res = (-b - sqrtterm) / (2 * a);

	if (res < 0 || res > 1 + CMP_EPSILON) {
		return false;
	}

	out_point = in_begin + line_vec * res;
	out_normal = out_point.normalized();
	return true;
}

real_t OrblitCircleShape2D::get_moment_of_inertia(real_t in_mass, const Size2 &in_scale) const {
	real_t a = radius * in_scale.x;
	real_t b = radius * in_scale.y;
	return in_mass * (a * a + b * b) / 4;
}

void OrblitCircleShape2D::set_data(const Variant &in_data_arg) {
	RETURN_IF(!in_data_arg.is_num());
	radius = in_data_arg;
	configure(Rect2(-radius, -radius, radius * 2, radius * 2));
}

Variant OrblitCircleShape2D::get_data() const {
	return radius;
}

/*********************************************************/
/*********************************************************/
/*********************************************************/

void OrblitRectangleShape2D::get_supports(const Vector2 &in_normal, Vector2 *out_supports, int &out_amount) const {
	for (int i = 0; i < 2; i++) {
		Vector2 ag;
		ag[i] = 1.0;
		real_t dp = ag.dot(in_normal);
		if (Math::abs(dp) <= segment_is_valid_support_threshold) {
			continue;
		}

		real_t sgn = dp > 0 ? 1.0 : -1.0;

		out_amount = 2;

		out_supports[0][i] = half_extents[i] * sgn;
		out_supports[0][i ^ 1] = half_extents[i ^ 1];

		out_supports[1][i] = half_extents[i] * sgn;
		out_supports[1][i ^ 1] = -half_extents[i ^ 1];

		return;
	}

	/* USE POINT */

	out_amount = 1;
	out_supports[0] = Vector2(
			(in_normal.x < 0) ? -half_extents.x : half_extents.x,
			(in_normal.y < 0) ? -half_extents.y : half_extents.y);
}

bool OrblitRectangleShape2D::contains_point(const Vector2 &in_point) const {
	real_t x = in_point.x;
	real_t y = in_point.y;
	real_t edge_x = half_extents.x;
	real_t edge_y = half_extents.y;
	return (x >= -edge_x) && (x < edge_x) && (y >= -edge_y) && (y < edge_y);
}

bool OrblitRectangleShape2D::intersect_segment(const Vector2 &in_begin, const Vector2 &in_end_arg, Vector2 &out_point, Vector2 &out_normal) const {
	return get_aabb().intersects_segment(in_begin, in_end_arg, &out_point, &out_normal);
}

real_t OrblitRectangleShape2D::get_moment_of_inertia(real_t in_mass, const Size2 &in_scale) const {
	Vector2 he2 = half_extents * 2 * in_scale;
	return in_mass * he2.dot(he2) / 12.0;
}

void OrblitRectangleShape2D::set_data(const Variant &in_data_arg) {
	RETURN_IF(in_data_arg.get_type() != Variant::VECTOR2);

	half_extents = in_data_arg;
	configure(Rect2(-half_extents, half_extents * 2.0));
}

Variant OrblitRectangleShape2D::get_data() const {
	return half_extents;
}

/*********************************************************/
/*********************************************************/
/*********************************************************/

void OrblitCapsuleShape2D::get_supports(const Vector2 &in_normal, Vector2 *out_supports, int &out_amount) const {
	Vector2 n = in_normal;

	real_t h = height * 0.5 - radius; // half-height of the rectangle part

	if (h > 0 && Math::abs(n.x) > segment_is_valid_support_threshold) {
		// make it flat
		n.y = 0.0;
		n.x = SIGN(n.x) * radius;

		out_amount = 2;
		out_supports[0] = n;
		out_supports[0].y += h;
		out_supports[1] = n;
		out_supports[1].y -= h;
	} else {
		n *= radius;
		n.y += (n.y > 0) ? h : -h;
		out_amount = 1;
		*out_supports = n;
	}
}

bool OrblitCapsuleShape2D::contains_point(const Vector2 &in_point) const {
	Vector2 p = in_point;
	p.y = Math::abs(p.y);
	p.y -= height * 0.5 - radius;
	if (p.y < 0) {
		p.y = 0;
	}

	return p.length_squared() < radius * radius;
}

bool OrblitCapsuleShape2D::intersect_segment(const Vector2 &in_begin, const Vector2 &in_end_arg, Vector2 &out_point, Vector2 &out_normal) const {
	real_t d = 1e10;
	Vector2 n = (in_end_arg - in_begin).normalized();
	bool collided = false;

	//try spheres
	for (int i = 0; i < 2; i++) {
		Vector2 begin = in_begin;
		Vector2 end = in_end_arg;
		real_t ofs = (i == 0) ? -height * 0.5 + radius : height * 0.5 - radius;
		begin.y += ofs;
		end.y += ofs;

		Vector2 line_vec = end - begin;

		real_t a, b, c;

		a = line_vec.dot(line_vec);
		b = 2 * begin.dot(line_vec);
		c = begin.dot(begin) - radius * radius;

		real_t sqrtterm = b * b - 4 * a * c;

		if (sqrtterm < 0) {
			continue;
		}

		sqrtterm = Math::sqrt(sqrtterm);
		real_t res = (-b - sqrtterm) / (2 * a);

		if (res < 0 || res > 1 + CMP_EPSILON) {
			continue;
		}

		Vector2 point = begin + line_vec * res;
		Vector2 pointf(point.x, point.y - ofs);
		real_t pd = n.dot(pointf);
		if (pd < d) {
			out_point = pointf;
			out_normal = point.normalized();
			d = pd;
			collided = true;
		}
	}

	Vector2 rpos, rnorm;
	if (Rect2(Point2(-radius, -height * 0.5 + radius), Size2(radius * 2.0, height - radius * 2)).intersects_segment(in_begin, in_end_arg, &rpos, &rnorm)) {
		real_t pd = n.dot(rpos);
		if (pd < d) {
			out_point = rpos;
			out_normal = rnorm;
			d = pd;
			collided = true;
		}
	}

	//return get_aabb().intersects_segment(in_begin,in_end_arg,&out_point,&out_normal);
	return collided; //todo
}

real_t OrblitCapsuleShape2D::get_moment_of_inertia(real_t in_mass, const Size2 &in_scale) const {
	Vector2 he2 = Vector2(radius * 2, height) * in_scale;
	return in_mass * he2.dot(he2) / 12.0;
}

void OrblitCapsuleShape2D::set_data(const Variant &in_data_arg) {
	RETURN_IF(in_data_arg.get_type() != Variant::ARRAY && in_data_arg.get_type() != Variant::VECTOR2);

	if (in_data_arg.get_type() == Variant::ARRAY) {
		Array arr = in_data_arg;
		RETURN_IF(arr.size() != 2);
		height = arr[0];
		radius = arr[1];
	} else {
		Point2 p = in_data_arg;
		radius = p.x;
		height = p.y;
	}

	Point2 he(radius, height * 0.5);
	configure(Rect2(-he, he * 2));
}

Variant OrblitCapsuleShape2D::get_data() const {
	return Point2(height, radius);
}

/*********************************************************/
/*********************************************************/
/*********************************************************/

void OrblitConvexPolygonShape2D::get_supports(const Vector2 &in_normal, Vector2 *out_supports, int &out_amount) const {
	int support_idx = -1;
	real_t d = -1e10;
	out_amount = 0;

	for (int i = 0; i < point_count; i++) {
		//test point
		real_t ld = in_normal.dot(points[i].pos);
		if (ld > d) {
			support_idx = i;
			d = ld;
		}

		//test segment
		if (points[i].normal.dot(in_normal) > segment_is_valid_support_threshold) {
			out_amount = 2;
			out_supports[0] = points[i].pos;
			out_supports[1] = points[(i + 1) % point_count].pos;
			return;
		}
	}

	RETURN_IF_MSG(support_idx == -1, "Convex polygon shape support not found.");

	out_amount = 1;
	out_supports[0] = points[support_idx].pos;
}

bool OrblitConvexPolygonShape2D::contains_point(const Vector2 &in_point) const {
	bool out = false;
	bool in = false;

	for (int i = 0; i < point_count; i++) {
		real_t d = points[i].normal.dot(in_point) - points[i].normal.dot(points[i].pos);
		if (d > 0) {
			out = true;
		} else {
			in = true;
		}
	}

	return in != out;
}

bool OrblitConvexPolygonShape2D::intersect_segment(const Vector2 &in_begin, const Vector2 &in_end_arg, Vector2 &out_point, Vector2 &out_normal) const {
	Vector2 n = (in_end_arg - in_begin).normalized();
	real_t d = 1e10;
	bool inters = false;

	for (int i = 0; i < point_count; i++) {
		Vector2 res;

		if (!Geometry2D::segment_intersects_segment(in_begin, in_end_arg, points[i].pos, points[(i + 1) % point_count].pos, &res)) {
			continue;
		}

		real_t nd = n.dot(res);
		if (nd < d) {
			d = nd;
			out_point = res;
			out_normal = points[i].normal;
			inters = true;
		}
	}

	return inters;
}

real_t OrblitConvexPolygonShape2D::get_moment_of_inertia(real_t in_mass, const Size2 &in_scale) const {
	RETURN_VALUE_IF_MSG(point_count == 0, 0, "Convex polygon shape has no points.");
	Rect2 aabb_new;
	aabb_new.position = points[0].pos * in_scale;
	for (int i = 0; i < point_count; i++) {
		aabb_new.expand_to(points[i].pos * in_scale);
	}

	return in_mass * aabb_new.size.dot(aabb_new.size) / 12.0;
}

void OrblitConvexPolygonShape2D::set_data(const Variant &in_data_arg) {
#ifdef REAL_T_IS_DOUBLE
	RETURN_IF(in_data_arg.get_type() != Variant::PACKED_VECTOR2_ARRAY && in_data_arg.get_type() != Variant::PACKED_FLOAT64_ARRAY);
#else
	RETURN_IF(in_data_arg.get_type() != Variant::PACKED_VECTOR2_ARRAY && in_data_arg.get_type() != Variant::PACKED_FLOAT32_ARRAY);
#endif

	if (points) {
		heap_delete_array(points);
	}
	points = nullptr;
	point_count = 0;

	if (in_data_arg.get_type() == Variant::PACKED_VECTOR2_ARRAY) {
		Vector<Vector2> arr = in_data_arg;
		RETURN_IF(arr.is_empty());
		point_count = arr.size();
		points = heap_new_array(Point, point_count);
		const Vector2 *r = arr.ptr();

		for (int i = 0; i < point_count; i++) {
			points[i].pos = r[i];
		}

		for (int i = 0; i < point_count; i++) {
			Vector2 p = points[i].pos;
			Vector2 pn = points[(i + 1) % point_count].pos;
			points[i].normal = (pn - p).orthogonal().normalized();
		}
	} else {
		Vector<real_t> dvr = in_data_arg;
		point_count = dvr.size() / 4;
		RETURN_IF(point_count == 0);

		points = heap_new_array(Point, point_count);
		const real_t *r = dvr.ptr();

		for (int i = 0; i < point_count; i++) {
			int idx = i << 2;
			points[i].pos.x = r[idx + 0];
			points[i].pos.y = r[idx + 1];
			points[i].normal.x = r[idx + 2];
			points[i].normal.y = r[idx + 3];
		}
	}

	RETURN_IF(point_count == 0);
	Rect2 aabb_new;
	aabb_new.position = points[0].pos;
	for (int i = 1; i < point_count; i++) {
		aabb_new.expand_to(points[i].pos);
	}

	configure(aabb_new);
}

Variant OrblitConvexPolygonShape2D::get_data() const {
	Vector<Vector2> dvr;

	dvr.resize(point_count);

	for (int i = 0; i < point_count; i++) {
		dvr.set(i, points[i].pos);
	}

	return dvr;
}

OrblitConvexPolygonShape2D::~OrblitConvexPolygonShape2D() {
	if (points) {
		heap_delete_array(points);
	}
}

//////////////////////////////////////////////////

void OrblitConcavePolygonShape2D::get_supports(const Vector2 &in_normal, Vector2 *out_supports, int &out_amount) const {
	real_t d = -1e10;
	int idx = -1;
	for (int i = 0; i < points.size(); i++) {
		real_t ld = in_normal.dot(points[i]);
		if (ld > d) {
			d = ld;
			idx = i;
		}
	}

	out_amount = 1;
	RETURN_IF(idx == -1);
	*out_supports = points[idx];
}

bool OrblitConcavePolygonShape2D::contains_point(const Vector2 &in_point) const {
	return false; //sorry
}

bool OrblitConcavePolygonShape2D::intersect_segment(const Vector2 &in_begin, const Vector2 &in_end_arg, Vector2 &out_point, Vector2 &out_normal) const {
	if (segments.is_empty() || points.is_empty()) {
		return false;
	}

	uint32_t *stack = (uint32_t *)alloca(sizeof(int) * bvh_depth);

	enum {
		TEST_AABB_BIT = 0,
		VISIT_LEFT_BIT = 1,
		VISIT_RIGHT_BIT = 2,
		VISIT_DONE_BIT = 3,
		VISITED_BIT_SHIFT = 29,
		NODE_IDX_MASK = (1 << VISITED_BIT_SHIFT) - 1,
		VISITED_BIT_MASK = ~NODE_IDX_MASK,

	};

	Vector2 n = (in_end_arg - in_begin).normalized();
	real_t d = 1e10;
	bool inters = false;

	/*
	for(int i=0;i<bvh_depth;i++)
		stack[i]=0;
	*/

	int level = 0;

	const Segment *segmentptr = &segments[0];
	const Vector2 *pointptr = &points[0];
	const BVH *bvhptr = &bvh[0];

	stack[0] = 0;
	while (true) {
		uint32_t node = stack[level] & NODE_IDX_MASK;
		const BVH &bvh2 = bvhptr[node];
		bool done = false;

		switch (stack[level] >> VISITED_BIT_SHIFT) {
			case TEST_AABB_BIT: {
				bool valid = bvh2.aabb.intersects_segment(in_begin, in_end_arg);
				if (!valid) {
					stack[level] = (VISIT_DONE_BIT << VISITED_BIT_SHIFT) | node;

				} else {
					if (bvh2.left < 0) {
						const Segment &s = segmentptr[bvh2.right];
						Vector2 a = pointptr[s.points[0]];
						Vector2 b = pointptr[s.points[1]];

						Vector2 res;

						if (Geometry2D::segment_intersects_segment(in_begin, in_end_arg, a, b, &res)) {
							real_t nd = n.dot(res);
							if (nd < d) {
								d = nd;
								out_point = res;
								out_normal = (b - a).orthogonal().normalized();
								inters = true;
							}
						}

						stack[level] = (VISIT_DONE_BIT << VISITED_BIT_SHIFT) | node;

					} else {
						stack[level] = (VISIT_LEFT_BIT << VISITED_BIT_SHIFT) | node;
					}
				}
			}
				continue;
			case VISIT_LEFT_BIT: {
				stack[level] = (VISIT_RIGHT_BIT << VISITED_BIT_SHIFT) | node;
				stack[level + 1] = bvh2.left | TEST_AABB_BIT;
				level++;
			}
				continue;
			case VISIT_RIGHT_BIT: {
				stack[level] = (VISIT_DONE_BIT << VISITED_BIT_SHIFT) | node;
				stack[level + 1] = bvh2.right | TEST_AABB_BIT;
				level++;
			}
				continue;
			case VISIT_DONE_BIT: {
				if (level == 0) {
					done = true;
					break;
				} else {
					level--;
				}
			}
				continue;
		}

		if (done) {
			break;
		}
	}

	if (inters) {
		if (n.dot(out_normal) > 0) {
			out_normal = -out_normal;
		}
	}

	return inters;
}

int OrblitConcavePolygonShape2D::_generate_bvh(BVH *in_bvh, int in_len_arg, int in_depth) {
	if (in_len_arg == 1) {
		bvh_depth = MAX(in_depth, bvh_depth);
		bvh.push_back(*in_bvh);
		return bvh.size() - 1;
	}

	//else sort best

	Rect2 global_aabb = in_bvh[0].aabb;
	for (int i = 1; i < in_len_arg; i++) {
		global_aabb = global_aabb.merge(in_bvh[i].aabb);
	}

	if (global_aabb.size.x > global_aabb.size.y) {
		SortArray<BVH, BVH_CompareX> sort;
		sort.sort(in_bvh, in_len_arg);

	} else {
		SortArray<BVH, BVH_CompareY> sort;
		sort.sort(in_bvh, in_len_arg);
	}

	int median = in_len_arg / 2;

	BVH node;
	node.aabb = global_aabb;
	int node_idx = bvh.size();
	bvh.push_back(node);

	int l = _generate_bvh(in_bvh, median, in_depth + 1);
	int r = _generate_bvh(&in_bvh[median], in_len_arg - median, in_depth + 1);
	bvh.write[node_idx].left = l;
	bvh.write[node_idx].right = r;

	return node_idx;
}

void OrblitConcavePolygonShape2D::set_data(const Variant &in_data_arg) {
#ifdef REAL_T_IS_DOUBLE
	RETURN_IF(in_data_arg.get_type() != Variant::PACKED_VECTOR2_ARRAY && in_data_arg.get_type() != Variant::PACKED_FLOAT64_ARRAY);
#else
	RETURN_IF(in_data_arg.get_type() != Variant::PACKED_VECTOR2_ARRAY && in_data_arg.get_type() != Variant::PACKED_FLOAT32_ARRAY);
#endif

	Rect2 aabb_new;

	if (in_data_arg.get_type() == Variant::PACKED_VECTOR2_ARRAY) {
		Vector<Vector2> p2arr = in_data_arg;
		int len = p2arr.size();
		RETURN_IF(len % 2);

		segments.clear();
		points.clear();
		bvh.clear();
		bvh_depth = 1;

		if (len == 0) {
			configure(aabb_new);
			return;
		}

		const Vector2 *arr = p2arr.ptr();

		HashMap<Point2, int> pointmap;
		for (int i = 0; i < len; i += 2) {
			Point2 p1 = arr[i];
			Point2 p2 = arr[i + 1];
			int idx_p1, idx_p2;

			if (pointmap.has(p1)) {
				idx_p1 = pointmap[p1];
			} else {
				idx_p1 = pointmap.size();
				pointmap[p1] = idx_p1;
			}

			if (pointmap.has(p2)) {
				idx_p2 = pointmap[p2];
			} else {
				idx_p2 = pointmap.size();
				pointmap[p2] = idx_p2;
			}

			Segment s;
			s.points[0] = idx_p1;
			s.points[1] = idx_p2;
			segments.push_back(s);
		}

		points.resize(pointmap.size());
		aabb_new.position = pointmap.begin()->key;
		for (const KeyValue<Point2, int> &E : pointmap) {
			aabb_new.expand_to(E.key);
			points.write[E.value] = E.key;
		}

		Vector<BVH> main_vbh;
		main_vbh.resize(segments.size());
		for (int i = 0; i < main_vbh.size(); i++) {
			main_vbh.write[i].aabb.position = points[segments[i].points[0]];
			main_vbh.write[i].aabb.expand_to(points[segments[i].points[1]]);
			main_vbh.write[i].left = -1;
			main_vbh.write[i].right = i;
		}

		_generate_bvh(main_vbh.ptrw(), main_vbh.size(), 1);

	} else {
		//dictionary with arrays
	}

	configure(aabb_new);
}

Variant OrblitConcavePolygonShape2D::get_data() const {
	Vector<Vector2> rsegments;
	int len = segments.size();
	rsegments.resize(len * 2);
	Vector2 *w = rsegments.ptrw();
	for (int i = 0; i < len; i++) {
		w[(i << 1) + 0] = points[segments[i].points[0]];
		w[(i << 1) + 1] = points[segments[i].points[1]];
	}

	return rsegments;
}

void OrblitConcavePolygonShape2D::cull(const Rect2 &in_local_aabb, QueryCallback in_callback, void *in_userdata) const {
	uint32_t *stack = (uint32_t *)alloca(sizeof(int) * bvh_depth);

	enum {
		TEST_AABB_BIT = 0,
		VISIT_LEFT_BIT = 1,
		VISIT_RIGHT_BIT = 2,
		VISIT_DONE_BIT = 3,
		VISITED_BIT_SHIFT = 29,
		NODE_IDX_MASK = (1 << VISITED_BIT_SHIFT) - 1,
		VISITED_BIT_MASK = ~NODE_IDX_MASK,

	};

	/*
	for(int i=0;i<bvh_depth;i++)
		stack[i]=0;
	*/

	if (segments.is_empty() || points.is_empty() || bvh.is_empty()) {
		return;
	}

	int level = 0;

	const Segment *segmentptr = &segments[0];
	const Vector2 *pointptr = &points[0];
	const BVH *bvhptr = &bvh[0];

	stack[0] = 0;
	while (true) {
		uint32_t node = stack[level] & NODE_IDX_MASK;
		const BVH &bvh2 = bvhptr[node];

		switch (stack[level] >> VISITED_BIT_SHIFT) {
			case TEST_AABB_BIT: {
				bool valid = in_local_aabb.intersects(bvh2.aabb);
				if (!valid) {
					stack[level] = (VISIT_DONE_BIT << VISITED_BIT_SHIFT) | node;

				} else {
					if (bvh2.left < 0) {
						const Segment &s = segmentptr[bvh2.right];
						Vector2 a = pointptr[s.points[0]];
						Vector2 b = pointptr[s.points[1]];

						OrblitSegmentShape2D ss(a, b, (b - a).orthogonal().normalized());

						if (in_callback(in_userdata, &ss)) {
							return;
						}
						stack[level] = (VISIT_DONE_BIT << VISITED_BIT_SHIFT) | node;

					} else {
						stack[level] = (VISIT_LEFT_BIT << VISITED_BIT_SHIFT) | node;
					}
				}
			}
				continue;
			case VISIT_LEFT_BIT: {
				stack[level] = (VISIT_RIGHT_BIT << VISITED_BIT_SHIFT) | node;
				stack[level + 1] = bvh2.left | TEST_AABB_BIT;
				level++;
			}
				continue;
			case VISIT_RIGHT_BIT: {
				stack[level] = (VISIT_DONE_BIT << VISITED_BIT_SHIFT) | node;
				stack[level + 1] = bvh2.right | TEST_AABB_BIT;
				level++;
			}
				continue;
			case VISIT_DONE_BIT: {
				if (level == 0) {
					return;
				} else {
					level--;
				}
			}
				continue;
		}
	}
}

/**************************************************************************/
/*  aabb.cpp                                                              */

#include "aabb.h"

#include "core/string/ustring.h"
#include "core/variant/variant.h"

real_t AABB::get_volume() const {
	return size.x * size.y * size.z;
}

void AABB::merge_with(const AABB &in_aabb_arg) {
#ifdef MATH_CHECKS
	if (unlikely(size.x < 0 || size.y < 0 || size.z < 0 || in_aabb_arg.size.x < 0 || in_aabb_arg.size.y < 0 || in_aabb_arg.size.z < 0)) {
		PRINT_ERROR("AABB size is negative, this is not supported. Use AABB.abs() to get an AABB with a positive size.");
	}
#endif
	Vector3 beg_1, beg_2;
	Vector3 end_1, end_2;
	Vector3 min, max;

	beg_1 = position;
	beg_2 = in_aabb_arg.position;
	end_1 = size + beg_1;
	end_2 = in_aabb_arg.size + beg_2;

	min.x = (beg_1.x < beg_2.x) ? beg_1.x : beg_2.x;
	min.y = (beg_1.y < beg_2.y) ? beg_1.y : beg_2.y;
	min.z = (beg_1.z < beg_2.z) ? beg_1.z : beg_2.z;

	max.x = (end_1.x > end_2.x) ? end_1.x : end_2.x;
	max.y = (end_1.y > end_2.y) ? end_1.y : end_2.y;
	max.z = (end_1.z > end_2.z) ? end_1.z : end_2.z;

	position = min;
	size = max - min;
}

bool AABB::is_equal_approx(const AABB &in_aabb_arg) const {
	return position.is_equal_approx(in_aabb_arg.position) && size.is_equal_approx(in_aabb_arg.size);
}

bool AABB::is_same(const AABB &in_aabb_arg) const {
	return position.is_same(in_aabb_arg.position) && size.is_same(in_aabb_arg.size);
}

bool AABB::is_finite() const {
	return position.is_finite() && size.is_finite();
}

AABB AABB::intersection(const AABB &in_aabb_arg) const {
#ifdef MATH_CHECKS
	if (unlikely(size.x < 0 || size.y < 0 || size.z < 0 || in_aabb_arg.size.x < 0 || in_aabb_arg.size.y < 0 || in_aabb_arg.size.z < 0)) {
		PRINT_ERROR("AABB size is negative, this is not supported. Use AABB.abs() to get an AABB with a positive size.");
	}
#endif
	Vector3 src_min = position;
	Vector3 src_max = position + size;
	Vector3 dst_min = in_aabb_arg.position;
	Vector3 dst_max = in_aabb_arg.position + in_aabb_arg.size;

	Vector3 min, max;

	if (src_min.x > dst_max.x || src_max.x < dst_min.x) {
		return AABB();
	} else {
		min.x = (src_min.x > dst_min.x) ? src_min.x : dst_min.x;
		max.x = (src_max.x < dst_max.x) ? src_max.x : dst_max.x;
	}

	if (src_min.y > dst_max.y || src_max.y < dst_min.y) {
		return AABB();
	} else {
		min.y = (src_min.y > dst_min.y) ? src_min.y : dst_min.y;
		max.y = (src_max.y < dst_max.y) ? src_max.y : dst_max.y;
	}

	if (src_min.z > dst_max.z || src_max.z < dst_min.z) {
		return AABB();
	} else {
		min.z = (src_min.z > dst_min.z) ? src_min.z : dst_min.z;
		max.z = (src_max.z < dst_max.z) ? src_max.z : dst_max.z;
	}

	return AABB(min, max - min);
}

// Note that this routine returns the BACKTRACKED (i.e. behind the ray origin)
// intersection point + normal if INSIDE the AABB.
// The caller can therefore decide when INSIDE whether to use the
// backtracked intersection, or use in_from as the intersection, and
// carry on progressing without e.g. reflecting against the normal.
bool AABB::find_intersects_ray(const Vector3 &in_from, const Vector3 &in_dir_arg, bool &out_inside, Vector3 *out_intersection_point, Vector3 *out_normal) const {
#ifdef MATH_CHECKS
	if (unlikely(size.x < 0 || size.y < 0 || size.z < 0)) {
		PRINT_ERROR("AABB size is negative, this is not supported. Use AABB.abs() to get an AABB with a positive size.");
	}
#endif
	Vector3 end = position + size;
	real_t tmin = -1e20;
	real_t tmax = 1e20;
	int axis = 0;

	// Make sure out_inside is always initialized,
	// to prevent reading uninitialized data in the client code.
	out_inside = false;

	for (int i = 0; i < 3; i++) {
		if (in_dir_arg[i] == 0) {
			if ((in_from[i] < position[i]) || (in_from[i] > end[i])) {
				return false;
			}
		} else { // ray not parallel to planes in this direction
			real_t t1 = (position[i] - in_from[i]) / in_dir_arg[i];
			real_t t2 = (end[i] - in_from[i]) / in_dir_arg[i];

			if (t1 > t2) {
				SWAP(t1, t2);
			}
			if (t1 >= tmin) {
				tmin = t1;
				axis = i;
			}
			if (t2 < tmax) {
				if (t2 < 0) {
					return false;
				}
				tmax = t2;
			}
			if (tmin > tmax) {
				return false;
			}
		}
	}

	// Did the ray start from inside the box?
	// In which case the intersection returned is the point of entry
	// (behind the ray start) or the calling routine can use the ray origin as intersection point.
	out_inside = tmin < 0;

	if (out_intersection_point) {
		*out_intersection_point = in_from + in_dir_arg * tmin;

		// Prevent float error by making sure the point is exactly
		// on the AABB border on the relevant axis.
		(*out_intersection_point)[axis] = (in_dir_arg[axis] >= 0) ? position[axis] : end[axis];
	}
	if (out_normal) {
		*out_normal = Vector3();
		(*out_normal)[axis] = (in_dir_arg[axis] >= 0) ? -1 : 1;
	}

	return true;
}

bool AABB::intersects_segment(const Vector3 &in_from, const Vector3 &in_to, Vector3 *out_intersection_point, Vector3 *out_normal) const {
#ifdef MATH_CHECKS
	if (unlikely(size.x < 0 || size.y < 0 || size.z < 0)) {
		PRINT_ERROR("AABB size is negative, this is not supported. Use AABB.abs() to get an AABB with a positive size.");
	}
#endif
	real_t min = 0, max = 1;
	int axis = 0;
	real_t sign = 0;

	for (int i = 0; i < 3; i++) {
		real_t seg_from = in_from[i];
		real_t seg_to = in_to[i];
		real_t box_begin = position[i];
		real_t box_end = box_begin + size[i];
		real_t cmin, cmax;
		real_t csign;

		if (seg_from < seg_to) {
			if (seg_from > box_end || seg_to < box_begin) {
				return false;
			}
			real_t length = seg_to - seg_from;
			cmin = (seg_from < box_begin) ? ((box_begin - seg_from) / length) : 0;
			cmax = (seg_to > box_end) ? ((box_end - seg_from) / length) : 1;
			csign = -1.0;

		} else {
			if (seg_to > box_end || seg_from < box_begin) {
				return false;
			}
			real_t length = seg_to - seg_from;
			cmin = (seg_from > box_end) ? (box_end - seg_from) / length : 0;
			cmax = (seg_to < box_begin) ? (box_begin - seg_from) / length : 1;
			csign = 1.0;
		}

		if (cmin > min) {
			min = cmin;
			axis = i;
			sign = csign;
		}
		if (cmax < max) {
			max = cmax;
		}
		if (max < min) {
			return false;
		}
	}

	Vector3 rel = in_to - in_from;

	if (out_normal) {
		Vector3 normal;
		normal[axis] = sign;
		*out_normal = normal;
	}

	if (out_intersection_point) {
		*out_intersection_point = in_from + rel * min;
	}

	return true;
}

bool AABB::intersects_plane(const Plane &in_plane) const {
	Vector3 points[8] = {
		Vector3(position.x, position.y, position.z),
		Vector3(position.x, position.y, position.z + size.z),
		Vector3(position.x, position.y + size.y, position.z),
		Vector3(position.x, position.y + size.y, position.z + size.z),
		Vector3(position.x + size.x, position.y, position.z),
		Vector3(position.x + size.x, position.y, position.z + size.z),
		Vector3(position.x + size.x, position.y + size.y, position.z),
		Vector3(position.x + size.x, position.y + size.y, position.z + size.z),
	};

	bool over = false;
	bool under = false;

	for (int i = 0; i < 8; i++) {
		if (in_plane.distance_to(points[i]) > 0) {
			over = true;
		} else {
			under = true;
		}
	}

	return under && over;
}

Vector3 AABB::get_longest_axis() const {
	Vector3 axis(1, 0, 0);
	real_t max_size = size.x;

	if (size.y > max_size) {
		axis = Vector3(0, 1, 0);
		max_size = size.y;
	}

	if (size.z > max_size) {
		axis = Vector3(0, 0, 1);
	}

	return axis;
}

int AABB::get_longest_axis_index() const {
	int axis = 0;
	real_t max_size = size.x;

	if (size.y > max_size) {
		axis = 1;
		max_size = size.y;
	}

	if (size.z > max_size) {
		axis = 2;
	}

	return axis;
}

Vector3 AABB::get_shortest_axis() const {
	Vector3 axis(1, 0, 0);
	real_t min_size = size.x;

	if (size.y < min_size) {
		axis = Vector3(0, 1, 0);
		min_size = size.y;
	}

	if (size.z < min_size) {
		axis = Vector3(0, 0, 1);
	}

	return axis;
}

int AABB::get_shortest_axis_index() const {
	int axis = 0;
	real_t min_size = size.x;

	if (size.y < min_size) {
		axis = 1;
		min_size = size.y;
	}

	if (size.z < min_size) {
		axis = 2;
	}

	return axis;
}

AABB AABB::merge(const AABB &in_with) const {
	AABB aabb = *this;
	aabb.merge_with(in_with);
	return aabb;
}

AABB AABB::expand(const Vector3 &in_vector) const {
	AABB aabb = *this;
	aabb.expand_to(in_vector);
	return aabb;
}

AABB AABB::grow(real_t in_by) const {
	AABB aabb = *this;
	aabb.grow_by(in_by);
	return aabb;
}

void AABB::get_edge(int in_edge, Vector3 &out_from, Vector3 &out_to) const {
	RETURN_IF_BAD_INDEX(in_edge, 12);
	switch (in_edge) {
		case 0: {
			out_from = Vector3(position.x + size.x, position.y, position.z);
			out_to = Vector3(position.x, position.y, position.z);
		} break;
		case 1: {
			out_from = Vector3(position.x + size.x, position.y, position.z + size.z);
			out_to = Vector3(position.x + size.x, position.y, position.z);
		} break;
		case 2: {
			out_from = Vector3(position.x, position.y, position.z + size.z);
			out_to = Vector3(position.x + size.x, position.y, position.z + size.z);

		} break;
		case 3: {
			out_from = Vector3(position.x, position.y, position.z);
			out_to = Vector3(position.x, position.y, position.z + size.z);

		} break;
		case 4: {
			out_from = Vector3(position.x, position.y + size.y, position.z);
			out_to = Vector3(position.x + size.x, position.y + size.y, position.z);
		} break;
		case 5: {
			out_from = Vector3(position.x + size.x, position.y + size.y, position.z);
			out_to = Vector3(position.x + size.x, position.y + size.y, position.z + size.z);
		} break;
		case 6: {
			out_from = Vector3(position.x + size.x, position.y + size.y, position.z + size.z);
			out_to = Vector3(position.x, position.y + size.y, position.z + size.z);

		} break;
		case 7: {
			out_from = Vector3(position.x, position.y + size.y, position.z + size.z);
			out_to = Vector3(position.x, position.y + size.y, position.z);

		} break;
		case 8: {
			out_from = Vector3(position.x, position.y, position.z + size.z);
			out_to = Vector3(position.x, position.y + size.y, position.z + size.z);

		} break;
		case 9: {
			out_from = Vector3(position.x, position.y, position.z);
			out_to = Vector3(position.x, position.y + size.y, position.z);

		} break;
		case 10: {
			out_from = Vector3(position.x + size.x, position.y, position.z);
			out_to = Vector3(position.x + size.x, position.y + size.y, position.z);

		} break;
		case 11: {
			out_from = Vector3(position.x + size.x, position.y, position.z + size.z);
			out_to = Vector3(position.x + size.x, position.y + size.y, position.z + size.z);

		} break;
	}
}

Variant AABB::intersects_segment_bind(const Vector3 &in_from, const Vector3 &in_to) const {
	Vector3 inters;
	if (intersects_segment(in_from, in_to, &inters)) {
		return inters;
	}
	return Variant();
}

Variant AABB::intersects_ray_bind(const Vector3 &in_from, const Vector3 &in_dir_arg) const {
	Vector3 inters;
	bool inside = false;

	if (find_intersects_ray(in_from, in_dir_arg, inside, &inters)) {
		// When inside the intersection point may be BEHIND the ray,
		// so for general use we return the ray origin.
		if (inside) {
			return in_from;
		}

		return inters;
	}
	return Variant();
}

AABB::operator String() const {
	return "[P: " + String(position) + ", S: " + String(size) + "]";
}

/**************************************************************************/
/*  rect2.cpp                                                             */

#include "rect2.h"

#include "core/math/rect2i.h"
#include "core/math/transform_planar.h"
#include "core/string/ustring.h"

bool Rect2::is_equal_approx(const Rect2 &in_rect_arg) const {
	return position.is_equal_approx(in_rect_arg.position) && size.is_equal_approx(in_rect_arg.size);
}

bool Rect2::is_same(const Rect2 &in_rect_arg) const {
	return position.is_same(in_rect_arg.position) && size.is_same(in_rect_arg.size);
}

bool Rect2::is_finite() const {
	return position.is_finite() && size.is_finite();
}

bool Rect2::intersects_segment(const Point2 &in_from, const Point2 &in_to, Point2 *out_pos_arg, Point2 *out_normal) const {
#ifdef MATH_CHECKS
	if (unlikely(size.x < 0 || size.y < 0)) {
		PRINT_ERROR("Rect2 size is negative, this is not supported. Use Rect2.abs() to get a Rect2 with a positive size.");
	}
#endif
	real_t min = 0, max = 1;
	int axis = 0;
	real_t sign = 0;

	for (int i = 0; i < 2; i++) {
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

	Vector2 rel = in_to - in_from;

	if (out_normal) {
		Vector2 normal;
		normal[axis] = sign;
		*out_normal = normal;
	}

	if (out_pos_arg) {
		*out_pos_arg = in_from + rel * min;
	}

	return true;
}

bool Rect2::intersects_ray(const Point2 &in_from, const Vector2 &in_dir_arg, Point2 *out_pos_arg) const {
#ifdef MATH_CHECKS
	if (unlikely(size.x < 0 || size.y < 0)) {
		PRINT_ERROR("Rect2 size is negative, this is not supported. Use Rect2.abs() to get a Rect2 with a positive size.");
	}
#endif
	// Slab method for ray-AABB intersection. See https://tavianator.com/fast-branchless-raybounding-box-intersections/

	Vector2 dir = in_dir_arg.normalized();
	// Avoid division by zero by ensuring an epsilon value.
	if (Math::is_zero_approx(dir.x)) {
		dir.x = 1e-10;
	}
	if (Math::is_zero_approx(dir.y)) {
		dir.y = 1e-10;
	}

	real_t t_x1 = (position.x - in_from.x) / dir.x;
	real_t t_x2 = (position.x + size.x - in_from.x) / dir.x;
	real_t t_y1 = (position.y - in_from.y) / dir.y;
	real_t t_y2 = (position.y + size.y - in_from.y) / dir.y;

	real_t t_min = MAX(MIN(t_x1, t_x2), MIN(t_y1, t_y2));
	real_t t_max = MIN(MAX(t_x1, t_x2), MAX(t_y1, t_y2));

	if (t_max < 0 || t_min > t_max) {
		return false;
	}

	if (out_pos_arg) {
		*out_pos_arg = in_from + dir * (t_min >= 0 ? t_min : t_max);
	}

	return true;
}

bool Rect2::intersects_transformed(const Transform2D &in_xform, const Rect2 &in_rect_arg) const {
#ifdef MATH_CHECKS
	if (unlikely(size.x < 0 || size.y < 0 || in_rect_arg.size.x < 0 || in_rect_arg.size.y < 0)) {
		PRINT_ERROR("Rect2 size is negative, this is not supported. Use Rect2.abs() to get a Rect2 with a positive size.");
	}
#endif
	//SAT intersection between local and transformed rect2

	Vector2 xf_points[4] = {
		in_xform.xform(in_rect_arg.position),
		in_xform.xform(Vector2(in_rect_arg.position.x + in_rect_arg.size.x, in_rect_arg.position.y)),
		in_xform.xform(Vector2(in_rect_arg.position.x, in_rect_arg.position.y + in_rect_arg.size.y)),
		in_xform.xform(Vector2(in_rect_arg.position.x + in_rect_arg.size.x, in_rect_arg.position.y + in_rect_arg.size.y)),
	};

	real_t low_limit;

	//base rect2 first (faster)

	if (xf_points[0].y > position.y) {
		goto next1;
	}
	if (xf_points[1].y > position.y) {
		goto next1;
	}
	if (xf_points[2].y > position.y) {
		goto next1;
	}
	if (xf_points[3].y > position.y) {
		goto next1;
	}

	return false;

next1:

	low_limit = position.y + size.y;

	if (xf_points[0].y < low_limit) {
		goto next2;
	}
	if (xf_points[1].y < low_limit) {
		goto next2;
	}
	if (xf_points[2].y < low_limit) {
		goto next2;
	}
	if (xf_points[3].y < low_limit) {
		goto next2;
	}

	return false;

next2:

	if (xf_points[0].x > position.x) {
		goto next3;
	}
	if (xf_points[1].x > position.x) {
		goto next3;
	}
	if (xf_points[2].x > position.x) {
		goto next3;
	}
	if (xf_points[3].x > position.x) {
		goto next3;
	}

	return false;

next3:

	low_limit = position.x + size.x;

	if (xf_points[0].x < low_limit) {
		goto next4;
	}
	if (xf_points[1].x < low_limit) {
		goto next4;
	}
	if (xf_points[2].x < low_limit) {
		goto next4;
	}
	if (xf_points[3].x < low_limit) {
		goto next4;
	}

	return false;

next4:

	Vector2 xf_points2[4] = {
		position,
		Vector2(position.x + size.x, position.y),
		Vector2(position.x, position.y + size.y),
		Vector2(position.x + size.x, position.y + size.y),
	};

	real_t maxa = in_xform.columns[0].dot(xf_points2[0]);
	real_t mina = maxa;

	real_t dp = in_xform.columns[0].dot(xf_points2[1]);
	maxa = MAX(dp, maxa);
	mina = MIN(dp, mina);

	dp = in_xform.columns[0].dot(xf_points2[2]);
	maxa = MAX(dp, maxa);
	mina = MIN(dp, mina);

	dp = in_xform.columns[0].dot(xf_points2[3]);
	maxa = MAX(dp, maxa);
	mina = MIN(dp, mina);

	real_t maxb = in_xform.columns[0].dot(xf_points[0]);
	real_t minb = maxb;

	dp = in_xform.columns[0].dot(xf_points[1]);
	maxb = MAX(dp, maxb);
	minb = MIN(dp, minb);

	dp = in_xform.columns[0].dot(xf_points[2]);
	maxb = MAX(dp, maxb);
	minb = MIN(dp, minb);

	dp = in_xform.columns[0].dot(xf_points[3]);
	maxb = MAX(dp, maxb);
	minb = MIN(dp, minb);

	if (mina > maxb) {
		return false;
	}
	if (minb > maxa) {
		return false;
	}

	maxa = in_xform.columns[1].dot(xf_points2[0]);
	mina = maxa;

	dp = in_xform.columns[1].dot(xf_points2[1]);
	maxa = MAX(dp, maxa);
	mina = MIN(dp, mina);

	dp = in_xform.columns[1].dot(xf_points2[2]);
	maxa = MAX(dp, maxa);
	mina = MIN(dp, mina);

	dp = in_xform.columns[1].dot(xf_points2[3]);
	maxa = MAX(dp, maxa);
	mina = MIN(dp, mina);

	maxb = in_xform.columns[1].dot(xf_points[0]);
	minb = maxb;

	dp = in_xform.columns[1].dot(xf_points[1]);
	maxb = MAX(dp, maxb);
	minb = MIN(dp, minb);

	dp = in_xform.columns[1].dot(xf_points[2]);
	maxb = MAX(dp, maxb);
	minb = MIN(dp, minb);

	dp = in_xform.columns[1].dot(xf_points[3]);
	maxb = MAX(dp, maxb);
	minb = MIN(dp, minb);

	if (mina > maxb) {
		return false;
	}
	if (minb > maxa) {
		return false;
	}

	return true;
}

Rect2 Rect2::intersection_transformed(const Transform2D &in_xform, const Rect2 &in_rect_arg) const {
#ifdef MATH_CHECKS
	if (unlikely(size.x < 0 || size.y < 0 || in_rect_arg.size.x < 0 || in_rect_arg.size.y < 0)) {
		PRINT_ERROR("Rect2 size is negative, this is not supported. Use Rect2.abs() to get a Rect2 with a positive size.");
	}
#endif

	if ((Math::is_zero_approx(in_xform.columns[0].y) && Math::is_zero_approx(in_xform.columns[1].x)) ||
			(Math::is_zero_approx(in_xform.columns[0].x) && Math::is_zero_approx(in_xform.columns[1].y))) {
		return intersection(in_xform.xform(in_rect_arg));
	}

	if (!intersects_transformed(in_xform, in_rect_arg)) {
		return Rect2();
	}

	const Vector2 xf_points[4] = {
		in_xform.xform(in_rect_arg.position),
		in_xform.xform(Vector2(in_rect_arg.position.x + in_rect_arg.size.x, in_rect_arg.position.y)),
		in_xform.xform(Vector2(in_rect_arg.position.x + in_rect_arg.size.x, in_rect_arg.position.y + in_rect_arg.size.y)),
		in_xform.xform(Vector2(in_rect_arg.position.x, in_rect_arg.position.y + in_rect_arg.size.y)),
	};

	// Use Sutherland–Hodgman algorithm.

	Vector2 subject[8];
	int subject_count = 4;
	subject[0] = xf_points[0];
	subject[1] = xf_points[1];
	subject[2] = xf_points[2];
	subject[3] = xf_points[3];

	const Vector2 min = position;
	const Vector2 max = position + size;
	Vector2 intersected;

	for (int edge = 0; edge < 4; edge++) {
		const int axis = edge % 2;
		const int another_axis = 1 - axis;
		const bool is_min = (edge < 2);
		intersected[axis] = is_min ? min[axis] : max[axis];

		Vector2 output[8];
		int output_count = 0;

		Vector2 prev = subject[subject_count - 1];
		bool prev_in_halfplane = is_min ? (prev[axis] >= intersected[axis]) : (prev[axis] <= intersected[axis]);

		for (int i = 0; i < subject_count; i++) {
			const Vector2 &curr = subject[i];
			bool curr_in_halfplane = is_min ? (curr[axis] >= intersected[axis]) : (curr[axis] <= intersected[axis]);
			if (prev_in_halfplane != curr_in_halfplane) {
				// Entering/exiting the half-plane.
				real_t t = (intersected[axis] - prev[axis]) / (curr[axis] - prev[axis]);
				intersected[another_axis] = prev[another_axis] + (curr[another_axis] - prev[another_axis]) * t;
				output[output_count++] = intersected;
			}
			if (curr_in_halfplane) {
				output[output_count++] = curr;
			}
			prev = curr;
			prev_in_halfplane = curr_in_halfplane;
		}

		for (int i = 0; i < output_count; i++) {
			subject[i] = output[i];
		}

		subject_count = output_count;
		if (subject_count == 0) {
			break;
		}
	}

	if (subject_count > 0) {
		return Rect2::from_points(subject, subject_count);
	}

	// Perform a reverse containment test; the current rect may be inside the transformed rect.

	const Vector2 corners[4] = {
		position,
		Vector2(max.x, min.y),
		max,
		Vector2(min.x, max.y)
	};

	Vector2 inside_points[4];
	int inside_count = 0;

	for (int point_idx = 0; point_idx < 4; point_idx++) {
		bool has_pos = false;
		bool has_neg = false;
		for (int idx = 0; idx < 4; idx++) {
			const int next_idx = (idx + 1) % 4;
			Vector2 v0 = xf_points[next_idx] - xf_points[idx];
			Vector2 v1 = corners[point_idx] - xf_points[idx];
			real_t cross = v0.cross(v1);
			if (cross > CMP_EPSILON) {
				has_pos = true;
			}
			if (cross < -CMP_EPSILON) {
				has_neg = true;
			}
			if (has_pos && has_neg) {
				break;
			}
		}
		if (!(has_pos && has_neg)) {
			inside_points[inside_count++] = corners[point_idx];
		}
	}

	return inside_count > 0 ? Rect2::from_points(inside_points, inside_count) : Rect2();
}

Rect2::operator String() const {
	return "[P: " + position.operator String() + ", S: " + size.operator String() + "]";
}

Rect2::operator Rect2i() const {
	return Rect2i(position, size);
}

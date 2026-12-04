/**************************************************************************/
/*  rect2.h                                                               */

#pragma once

#include "core/containers/hashfuncs.h"
#include "core/error/error_macros.h"
#include "core/math/vector2.h"

class String;
struct Rect2i;
struct Transform2D;

struct [[nodiscard]] Rect2 {
	Point2 position;
	Size2 size;

	const Vector2 &get_position() const { return position; }
	void set_position(const Vector2 &in_pos_arg) { position = in_pos_arg; }
	const Vector2 &get_size() const { return size; }
	void set_size(const Vector2 &in_size_arg) { size = in_size_arg; }

	real_t get_area() const { return size.width * size.height; }

	_FORCE_INLINE_ Vector2 get_center() const { return position + (size * 0.5f); }

	inline bool intersects(const Rect2 &in_rect_arg, bool in_include_borders = false) const {
#ifdef MATH_CHECKS
		if (unlikely(size.x < 0 || size.y < 0 || in_rect_arg.size.x < 0 || in_rect_arg.size.y < 0)) {
			PRINT_ERROR("Rect2 size is negative, this is not supported. Use Rect2.abs() to get a Rect2 with a positive size.");
		}
#endif
		if (in_include_borders) {
			if (position.x > (in_rect_arg.position.x + in_rect_arg.size.width)) {
				return false;
			}
			if ((position.x + size.width) < in_rect_arg.position.x) {
				return false;
			}
			if (position.y > (in_rect_arg.position.y + in_rect_arg.size.height)) {
				return false;
			}
			if ((position.y + size.height) < in_rect_arg.position.y) {
				return false;
			}
		} else {
			if (position.x >= (in_rect_arg.position.x + in_rect_arg.size.width)) {
				return false;
			}
			if ((position.x + size.width) <= in_rect_arg.position.x) {
				return false;
			}
			if (position.y >= (in_rect_arg.position.y + in_rect_arg.size.height)) {
				return false;
			}
			if ((position.y + size.height) <= in_rect_arg.position.y) {
				return false;
			}
		}

		return true;
	}

	inline real_t distance_to(const Vector2 &in_point) const {
#ifdef MATH_CHECKS
		if (unlikely(size.x < 0 || size.y < 0)) {
			PRINT_ERROR("Rect2 size is negative, this is not supported. Use Rect2.abs() to get a Rect2 with a positive size.");
		}
#endif
		real_t dist = 0.0;
		bool inside = true;

		if (in_point.x < position.x) {
			real_t d = position.x - in_point.x;
			dist = d;
			inside = false;
		}
		if (in_point.y < position.y) {
			real_t d = position.y - in_point.y;
			dist = inside ? d : MIN(dist, d);
			inside = false;
		}
		if (in_point.x >= (position.x + size.x)) {
			real_t d = in_point.x - (position.x + size.x);
			dist = inside ? d : MIN(dist, d);
			inside = false;
		}
		if (in_point.y >= (position.y + size.y)) {
			real_t d = in_point.y - (position.y + size.y);
			dist = inside ? d : MIN(dist, d);
			inside = false;
		}

		if (inside) {
			return 0;
		} else {
			return dist;
		}
	}

	bool intersects_transformed(const Transform2D &in_xform, const Rect2 &in_rect_arg) const;

	bool intersects_segment(const Point2 &in_from, const Point2 &in_to, Point2 *out_pos_arg = nullptr, Point2 *out_normal = nullptr) const;

	bool intersects_ray(const Point2 &in_from, const Vector2 &in_dir_arg, Point2 *out_pos_arg = nullptr) const;

	inline bool encloses(const Rect2 &in_rect_arg) const {
#ifdef MATH_CHECKS
		if (unlikely(size.x < 0 || size.y < 0 || in_rect_arg.size.x < 0 || in_rect_arg.size.y < 0)) {
			PRINT_ERROR("Rect2 size is negative, this is not supported. Use Rect2.abs() to get a Rect2 with a positive size.");
		}
#endif
		return (in_rect_arg.position.x >= position.x) && (in_rect_arg.position.y >= position.y) &&
				((in_rect_arg.position.x + in_rect_arg.size.x) <= (position.x + size.x)) &&
				((in_rect_arg.position.y + in_rect_arg.size.y) <= (position.y + size.y));
	}

	_FORCE_INLINE_ bool has_area() const {
		return size.x > 0.0f && size.y > 0.0f;
	}

	Rect2 intersection_transformed(const Transform2D &in_xform, const Rect2 &in_rect_arg) const;

	// Returns the intersection between two Rect2s or an empty Rect2 if there is no intersection.
	inline Rect2 intersection(const Rect2 &in_rect_arg) const {
		Rect2 new_rect = in_rect_arg;

		if (!intersects(new_rect)) {
			return Rect2();
		}

		new_rect.position = in_rect_arg.position.max(position);

		Point2 in_rect_end = in_rect_arg.position + in_rect_arg.size;
		Point2 end = position + size;

		new_rect.size = in_rect_end.min(end) - new_rect.position;

		return new_rect;
	}

	inline Rect2 merge(const Rect2 &in_rect_arg) const { ///< return a merged rect
#ifdef MATH_CHECKS
		if (unlikely(size.x < 0 || size.y < 0 || in_rect_arg.size.x < 0 || in_rect_arg.size.y < 0)) {
			PRINT_ERROR("Rect2 size is negative, this is not supported. Use Rect2.abs() to get a Rect2 with a positive size.");
		}
#endif
		Rect2 new_rect;

		new_rect.position = in_rect_arg.position.min(position);

		new_rect.size = (in_rect_arg.position + in_rect_arg.size).max(position + size);

		new_rect.size = new_rect.size - new_rect.position; // Make relative again.

		return new_rect;
	}

	inline bool has_point(const Point2 &in_point) const {
#ifdef MATH_CHECKS
		if (unlikely(size.x < 0 || size.y < 0)) {
			PRINT_ERROR("Rect2 size is negative, this is not supported. Use Rect2.abs() to get a Rect2 with a positive size.");
		}
#endif
		if (in_point.x < position.x) {
			return false;
		}
		if (in_point.y < position.y) {
			return false;
		}

		if (in_point.x >= (position.x + size.x)) {
			return false;
		}
		if (in_point.y >= (position.y + size.y)) {
			return false;
		}

		return true;
	}

	bool is_equal_approx(const Rect2 &in_rect_arg) const;
	bool is_same(const Rect2 &in_rect_arg) const;
	bool is_finite() const;

	constexpr bool operator==(const Rect2 &in_rect_arg) const { return position == in_rect_arg.position && size == in_rect_arg.size; }
	constexpr bool operator!=(const Rect2 &in_rect_arg) const { return position != in_rect_arg.position || size != in_rect_arg.size; }

	inline Rect2 grow(real_t in_amount) const {
		Rect2 g = *this;
		g.grow_by(in_amount);
		return g;
	}

	inline void grow_by(real_t in_amount) {
		position.x -= in_amount;
		position.y -= in_amount;
		size.width += in_amount * 2;
		size.height += in_amount * 2;
	}

	inline Rect2 grow_side(Side in_side, real_t in_amount) const {
		Rect2 g = *this;
		g = g.grow_individual((SIDE_LEFT == in_side) ? in_amount : 0,
				(SIDE_TOP == in_side) ? in_amount : 0,
				(SIDE_RIGHT == in_side) ? in_amount : 0,
				(SIDE_BOTTOM == in_side) ? in_amount : 0);
		return g;
	}

	inline Rect2 grow_side_bind(uint32_t in_side, real_t in_amount) const {
		return grow_side(Side(in_side), in_amount);
	}

	inline Rect2 grow_individual(real_t in_left_arg, real_t in_top, real_t in_right_arg, real_t in_bottom) const {
		Rect2 g = *this;
		g.position.x -= in_left_arg;
		g.position.y -= in_top;
		g.size.width += in_left_arg + in_right_arg;
		g.size.height += in_top + in_bottom;

		return g;
	}

	_FORCE_INLINE_ Rect2 expand(const Vector2 &in_vector) const {
		Rect2 r = *this;
		r.expand_to(in_vector);
		return r;
	}

	inline void expand_to(const Vector2 &in_vector) { // In place function for speed.
#ifdef MATH_CHECKS
		if (unlikely(size.x < 0 || size.y < 0)) {
			PRINT_ERROR("Rect2 size is negative, this is not supported. Use Rect2.abs() to get a Rect2 with a positive size.");
		}
#endif
		Vector2 begin = position;
		Vector2 end = position + size;

		if (in_vector.x < begin.x) {
			begin.x = in_vector.x;
		}
		if (in_vector.y < begin.y) {
			begin.y = in_vector.y;
		}

		if (in_vector.x > end.x) {
			end.x = in_vector.x;
		}
		if (in_vector.y > end.y) {
			end.y = in_vector.y;
		}

		position = begin;
		size = end - begin;
	}

	_FORCE_INLINE_ Rect2 abs() const {
		return Rect2(position + size.minf(0), size.abs());
	}

	_FORCE_INLINE_ Rect2 round() const {
		return Rect2(position.round(), size.round());
	}

	Vector2 get_support(const Vector2 &in_direction) const {
		Vector2 support = position;
		if (in_direction.x > 0.0f) {
			support.x += size.x;
		}
		if (in_direction.y > 0.0f) {
			support.y += size.y;
		}
		return support;
	}

	_FORCE_INLINE_ bool intersects_filled_polygon(const Vector2 *in_points_arg, int in_point_count) const {
		Vector2 center = get_center();
		int side_plus = 0;
		int side_minus = 0;
		Vector2 end = position + size;

		int i_f = in_point_count - 1;
		for (int i = 0; i < in_point_count; i++) {
			const Vector2 &a = in_points_arg[i_f];
			const Vector2 &b = in_points_arg[i];
			i_f = i;

			Vector2 r = (b - a);
			const real_t l = r.length();
			if (l == 0.0f) {
				continue;
			}

			// Check inside.
			Vector2 tg = r.orthogonal();
			const real_t s = tg.dot(center) - tg.dot(a);
			if (s < 0.0f) {
				side_plus++;
			} else {
				side_minus++;
			}

			// Check ray box.
			r /= l;
			Vector2 ir(1.0f / r.x, 1.0f / r.y);

			// lb is the corner of AABB with minimal coordinates - left bottom, rt is maximal corner
			// r.org is origin of ray
			Vector2 t13 = (position - a) * ir;
			Vector2 t24 = (end - a) * ir;

			const real_t tmin = MAX(MIN(t13.x, t24.x), MIN(t13.y, t24.y));
			const real_t tmax = MIN(MAX(t13.x, t24.x), MAX(t13.y, t24.y));

			// if tmax < 0, ray (line) is intersecting AABB, but the whole AABB is behind us
			if (tmax < 0 || tmin > tmax || tmin >= l) {
				continue;
			}

			return true;
		}

		if (side_plus * side_minus == 0) {
			return true; // All inside.
		} else {
			return false;
		}
	}

	_FORCE_INLINE_ void set_end(const Vector2 &in_end_arg) {
		size = in_end_arg - position;
	}

	_FORCE_INLINE_ Vector2 get_end() const {
		return position + size;
	}

	explicit operator String() const;
	operator Rect2i() const;

	uint32_t hash() const {
		uint32_t h = hash_murmur3_one_real(position.x);
		h = hash_murmur3_one_real(position.y, h);
		h = hash_murmur3_one_real(size.x, h);
		h = hash_murmur3_one_real(size.y, h);
		return hash_fmix32(h);
	}

	static Rect2 from_points(const Vector2 *in_points_arg, int in_point_count) {
		Rect2 result;
		RETURN_VALUE_IF_NULL_MSG(in_points_arg, result, "The pointer of points passed in is invalid.");
		RETURN_VALUE_IF_MSG(in_point_count <= 0, result, "The number of points passed in is invalid.");
		result.position = in_points_arg[0];
		Vector2 end = result.position;
		for (int i = 1; i < in_point_count; i++) {
			const Vector2 &p = in_points_arg[i];

			if (p.x < result.position.x) {
				result.position.x = p.x;
			} else if (p.x > end.x) {
				end.x = p.x;
			}
			if (p.y < result.position.y) {
				result.position.y = p.y;
			} else if (p.y > end.y) {
				end.y = p.y;
			}
		}
		result.size = end - result.position;
		return result;
	}

	Rect2() = default;
	constexpr Rect2(real_t in_x_arg, real_t in_y_arg, real_t in_width_arg, real_t in_height_arg) :
			position(Point2(in_x_arg, in_y_arg)),
			size(Size2(in_width_arg, in_height_arg)) {
	}
	constexpr Rect2(const Point2 &in_pos_arg, const Size2 &in_size_arg) :
			position(in_pos_arg),
			size(in_size_arg) {
	}
};

template <>
struct is_zero_constructible<Rect2> : std::true_type {};

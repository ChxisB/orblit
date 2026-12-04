/**************************************************************************/
/*  rect2i.h                                                              */

#pragma once

#include "core/containers/hashfuncs.h"
#include "core/error/error_macros.h"
#include "core/math/vector2i.h"

class String;
struct Rect2;

struct [[nodiscard]] Rect2i {
	Point2i position;
	Size2i size;

	const Point2i &get_position() const { return position; }
	void set_position(const Point2i &in_position) { position = in_position; }
	const Size2i &get_size() const { return size; }
	void set_size(const Size2i &in_size_arg) { size = in_size_arg; }

	int get_area() const { return size.width * size.height; }

	_FORCE_INLINE_ Vector2i get_center() const { return position + (size / 2); }

	inline bool intersects(const Rect2i &in_rect_arg) const {
#ifdef MATH_CHECKS
		if (unlikely(size.x < 0 || size.y < 0 || in_rect_arg.size.x < 0 || in_rect_arg.size.y < 0)) {
			PRINT_ERROR("Rect2i size is negative, this is not supported. Use Rect2i.abs() to get a Rect2i with a positive size.");
		}
#endif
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

		return true;
	}

	inline bool encloses(const Rect2i &in_rect_arg) const {
#ifdef MATH_CHECKS
		if (unlikely(size.x < 0 || size.y < 0 || in_rect_arg.size.x < 0 || in_rect_arg.size.y < 0)) {
			PRINT_ERROR("Rect2i size is negative, this is not supported. Use Rect2i.abs() to get a Rect2i with a positive size.");
		}
#endif
		return (in_rect_arg.position.x >= position.x) && (in_rect_arg.position.y >= position.y) &&
				((in_rect_arg.position.x + in_rect_arg.size.x) <= (position.x + size.x)) &&
				((in_rect_arg.position.y + in_rect_arg.size.y) <= (position.y + size.y));
	}

	_FORCE_INLINE_ bool has_area() const {
		return size.x > 0 && size.y > 0;
	}

	// Returns the intersection between two Rect2is or an empty Rect2i if there is no intersection.
	inline Rect2i intersection(const Rect2i &in_rect_arg) const {
		Rect2i new_rect = in_rect_arg;

		if (!intersects(new_rect)) {
			return Rect2i();
		}

		new_rect.position = in_rect_arg.position.max(position);

		Point2i in_rect_end = in_rect_arg.position + in_rect_arg.size;
		Point2i end = position + size;

		new_rect.size = in_rect_end.min(end) - new_rect.position;

		return new_rect;
	}

	inline Rect2i merge(const Rect2i &in_rect_arg) const { ///< return a merged rect
#ifdef MATH_CHECKS
		if (unlikely(size.x < 0 || size.y < 0 || in_rect_arg.size.x < 0 || in_rect_arg.size.y < 0)) {
			PRINT_ERROR("Rect2i size is negative, this is not supported. Use Rect2i.abs() to get a Rect2i with a positive size.");
		}
#endif
		Rect2i new_rect;

		new_rect.position = in_rect_arg.position.min(position);

		new_rect.size = (in_rect_arg.position + in_rect_arg.size).max(position + size);

		new_rect.size = new_rect.size - new_rect.position; // Make relative again.

		return new_rect;
	}
	bool has_point(const Point2i &in_point) const {
#ifdef MATH_CHECKS
		if (unlikely(size.x < 0 || size.y < 0)) {
			PRINT_ERROR("Rect2i size is negative, this is not supported. Use Rect2i.abs() to get a Rect2i with a positive size.");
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

	constexpr bool operator==(const Rect2i &in_rect_arg) const { return position == in_rect_arg.position && size == in_rect_arg.size; }
	constexpr bool operator!=(const Rect2i &in_rect_arg) const { return position != in_rect_arg.position || size != in_rect_arg.size; }

	Rect2i grow(int in_amount) const {
		Rect2i g = *this;
		g.position.x -= in_amount;
		g.position.y -= in_amount;
		g.size.width += in_amount * 2;
		g.size.height += in_amount * 2;
		return g;
	}

	inline Rect2i grow_side(Side in_side, int in_amount) const {
		Rect2i g = *this;
		g = g.grow_individual((SIDE_LEFT == in_side) ? in_amount : 0,
				(SIDE_TOP == in_side) ? in_amount : 0,
				(SIDE_RIGHT == in_side) ? in_amount : 0,
				(SIDE_BOTTOM == in_side) ? in_amount : 0);
		return g;
	}

	inline Rect2i grow_side_bind(uint32_t in_side, int in_amount) const {
		return grow_side(Side(in_side), in_amount);
	}

	inline Rect2i grow_individual(int in_left_arg, int in_top, int in_right_arg, int in_bottom) const {
		Rect2i g = *this;
		g.position.x -= in_left_arg;
		g.position.y -= in_top;
		g.size.width += in_left_arg + in_right_arg;
		g.size.height += in_top + in_bottom;

		return g;
	}

	_FORCE_INLINE_ Rect2i expand(const Vector2i &in_vector) const {
		Rect2i r = *this;
		r.expand_to(in_vector);
		return r;
	}

	inline void expand_to(const Point2i &in_vector) {
#ifdef MATH_CHECKS
		if (unlikely(size.x < 0 || size.y < 0)) {
			PRINT_ERROR("Rect2i size is negative, this is not supported. Use Rect2i.abs() to get a Rect2i with a positive size.");
		}
#endif
		Point2i begin = position;
		Point2i end = position + size;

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

	_FORCE_INLINE_ Rect2i abs() const {
		return Rect2i(position + size.mini(0), size.abs());
	}

	_FORCE_INLINE_ void set_end(const Vector2i &in_end_arg) {
		size = in_end_arg - position;
	}

	_FORCE_INLINE_ Vector2i get_end() const {
		return position + size;
	}

	explicit operator String() const;
	operator Rect2() const;

	uint32_t hash() const {
		uint32_t h = hash_murmur3_one_32(uint32_t(position.x));
		h = hash_murmur3_one_32(uint32_t(position.y), h);
		h = hash_murmur3_one_32(uint32_t(size.x), h);
		h = hash_murmur3_one_32(uint32_t(size.y), h);
		return hash_fmix32(h);
	}

	Rect2i() = default;
	constexpr Rect2i(int in_x_arg, int in_y_arg, int in_width_arg, int in_height_arg) :
			position(Point2i(in_x_arg, in_y_arg)),
			size(Size2i(in_width_arg, in_height_arg)) {
	}
	constexpr Rect2i(const Point2i &in_pos_arg, const Size2i &in_size_arg) :
			position(in_pos_arg),
			size(in_size_arg) {
	}
};

template <>
struct is_zero_constructible<Rect2i> : std::true_type {};

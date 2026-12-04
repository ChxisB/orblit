/**************************************************************************/
/*  convex_hull.cpp                                                       */

/*
Copyright (c) 2011 Ole Kniemeyer, MAXON, www.maxon.net

This software is provided 'as-is', without any express or implied warranty.
In no event will the authors be held liable for any damages arising from the use of this software.
Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it freely,
subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software. If you use this software in a product, an acknowledgment in the product documentation would be appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
*/

// This is an altered version of btConvexHullComputer from Bullet,
// https://github.com/bulletphysics/bullet3. The types, names and structure are
// rewritten, and the step that shrank a finished hull is removed.

// The method is Preparata and Hong's divide and conquer. Points are snapped to
// an integer grid, so every side test is exact. Sorted points are split in two,
// each half gets a hull, and the two are joined by wrapping a band of new faces
// around the seam between them.

#include "convex_hull.h"

#include "core/containers/a_hash_map.h"
#include "core/containers/local_vector.h"
#include "core/containers/paged_allocator.h"
#include "core/error/error_macros.h"
#include "core/math/aabb.h"

// A broken invariant is reported in debug builds and the work carries on. An odd
// collision hull is better than a crashed editor.
#ifdef DEBUG_ENABLED
#define HULL_CHECK(m_cond) \
	if (unlikely(!(m_cond))) { \
		PRINT_ERROR("Convex hull check failed: " _STR(m_cond)); \
	} else \
		((void)0)
#else
#define HULL_CHECK(m_cond) ((void)0)
#endif

namespace {

// The longest side of the points' box is split into this many grid cells.
constexpr int32_t GRID_CELLS = 10216;

// A difference or cross product of grid points.
struct WideVector {
	int64_t x;
	int64_t y;
	int64_t z;

	[[nodiscard]] bool is_zero() const {
		return x == 0 && y == 0 && z == 0;
	}

	[[nodiscard]] int64_t dot(const WideVector &in_other) const {
		return x * in_other.x + y * in_other.y + z * in_other.z;
	}
};

// A point on the grid. x follows the middle axis of the box, y the longest and z
// the shortest.
struct GridPoint {
	int32_t x = 0;
	int32_t y = 0;
	int32_t z = 0;

	GridPoint() = default;
	GridPoint(int32_t in_x, int32_t in_y, int32_t in_z) :
			x(in_x), y(in_y), z(in_z) {}

	bool operator==(const GridPoint &in_other) const {
		return x == in_other.x && y == in_other.y && z == in_other.z;
	}

	bool operator!=(const GridPoint &in_other) const {
		return !(*this == in_other);
	}

	GridPoint operator-(const GridPoint &in_other) const {
		return GridPoint(x - in_other.x, y - in_other.y, z - in_other.z);
	}

	[[nodiscard]] WideVector cross(const GridPoint &in_other) const {
		return { (int64_t)y * in_other.z - (int64_t)z * in_other.y, (int64_t)z * in_other.x - (int64_t)x * in_other.z, (int64_t)x * in_other.y - (int64_t)y * in_other.x };
	}

	[[nodiscard]] WideVector cross(const WideVector &in_other) const {
		return { y * in_other.z - z * in_other.y, z * in_other.x - x * in_other.z, x * in_other.y - y * in_other.x };
	}

	[[nodiscard]] int64_t dot(const GridPoint &in_other) const {
		return (int64_t)x * in_other.x + (int64_t)y * in_other.y + (int64_t)z * in_other.z;
	}

	[[nodiscard]] int64_t dot(const WideVector &in_other) const {
		return x * in_other.x + y * in_other.y + z * in_other.z;
	}
};

struct GridOrder {
	bool operator()(const GridPoint &in_left, const GridPoint &in_right) const {
		if (in_left.y != in_right.y) {
			return in_left.y < in_right.y;
		}
		if (in_left.x != in_right.x) {
			return in_left.x < in_right.x;
		}
		return in_left.z < in_right.z;
	}
};

// The 128 bit product of two 64 bit numbers, built from 32 bit halves so it
// works on compilers without a 128 bit type.
struct Product {
	uint64_t high;
	uint64_t low;

	static Product of(uint64_t in_left, uint64_t in_right) {
		const uint64_t left_low = (uint32_t)in_left;
		const uint64_t left_high = in_left >> 32;
		const uint64_t right_low = (uint32_t)in_right;
		const uint64_t right_high = in_right >> 32;
		const uint64_t low = left_low * right_low;
		const uint64_t cross_a = left_low * right_high;
		const uint64_t cross_b = left_high * right_low;
		const uint64_t middle = (low >> 32) + (uint32_t)cross_a + (uint32_t)cross_b;
		return { left_high * right_high + (cross_a >> 32) + (cross_b >> 32) + (middle >> 32), (middle << 32) | (uint32_t)low };
	}

	[[nodiscard]] int32_t compare(const Product &in_other) const {
		if (high != in_other.high) {
			return high < in_other.high ? -1 : 1;
		}
		if (low != in_other.low) {
			return low < in_other.low ? -1 : 1;
		}
		return 0;
	}
};

// A fraction compared exactly. A zero denominator means infinity, or no value
// at all when the numerator is zero too.
struct Ratio {
	uint64_t numerator = 0;
	uint64_t denominator = 0;
	int32_t sign = 0;

	Ratio(int64_t in_numerator, int64_t in_denominator) {
		if (in_numerator != 0) {
			sign = in_numerator > 0 ? 1 : -1;
			numerator = (uint64_t)(in_numerator > 0 ? in_numerator : -in_numerator);
		}
		if (in_denominator < 0) {
			sign = -sign;
			denominator = (uint64_t)-in_denominator;
		} else {
			denominator = (uint64_t)in_denominator;
		}
	}

	[[nodiscard]] bool is_minus_infinity() const {
		return sign < 0 && denominator == 0;
	}

	[[nodiscard]] bool is_undefined() const {
		return sign == 0 && denominator == 0;
	}

	[[nodiscard]] int32_t compare(const Ratio &in_other) const {
		if (sign != in_other.sign) {
			return sign - in_other.sign;
		}
		if (sign == 0) {
			return 0;
		}
		return sign * Product::of(numerator, in_other.denominator).compare(Product::of(denominator, in_other.numerator));
	}
};

struct Vertex;

// One direction of an edge. The edges leaving a vertex form a ring through
// next and prev.
struct HalfEdge {
	HalfEdge *next = nullptr;
	HalfEdge *prev = nullptr;
	HalfEdge *twin = nullptr;
	Vertex *target = nullptr;
	// While building, the merge that made the edge. While copying out, its index.
	int32_t stamp = -1;
};

struct Vertex {
	// Neighbors on the outline of the hull seen from the z direction.
	Vertex *ring_next = nullptr;
	Vertex *ring_prev = nullptr;
	HalfEdge *first_edge = nullptr;
	GridPoint point;
	int32_t output_index = -1;
};

// A finished hull of part of the points, known by the ends of its outline.
struct SubHull {
	Vertex *min_xy = nullptr;
	Vertex *max_xy = nullptr;
	Vertex *min_yx = nullptr;
	Vertex *max_yx = nullptr;
};

SubHull single_point_hull(Vertex *in_vertex) {
	in_vertex->ring_next = in_vertex;
	in_vertex->ring_prev = in_vertex;
	return { in_vertex, in_vertex, in_vertex, in_vertex };
}

enum class Turn {
	NONE,
	CLOCKWISE,
	COUNTER_CLOCKWISE,
};

// One of the two hulls while a band is wrapped between them. The sides are
// mirror images, so each names which way round its edge rings it moves.
struct SeamSide {
	HalfEdge *HalfEdge::*forward;
	HalfEdge *HalfEdge::*backward;
	Vertex *corner = nullptr;
	HalfEdge *arrived_by = nullptr;
	HalfEdge *first_new = nullptr;
	// Band edges made at this corner and not yet put into its ring.
	HalfEdge *pending_head = nullptr;
	HalfEdge *pending_tail = nullptr;

	void join(HalfEdge *in_first, HalfEdge *in_second) const {
		HULL_CHECK(in_first->twin->target == in_second->twin->target);
		in_first->*forward = in_second;
		in_second->*backward = in_first;
	}

	void add_pending(HalfEdge *in_edge) {
		if (pending_tail) {
			pending_tail->*forward = in_edge;
		} else {
			pending_head = in_edge;
		}
		in_edge->*backward = pending_tail;
		pending_tail = in_edge;
	}
};

// What the next face of the band turns about.
struct Pivot {
	GridPoint along; // From the first corner of the seam to the second.
	WideVector behind; // Normal of the face wrapped last.
	WideVector across; // Lies in that face, square to the seam.
};

// The edge of each hull that would carry the band on.
struct NextFace {
	HalfEdge *steepest0;
	HalfEdge *steepest1;
	// Negative takes the face from the first hull, positive from the second, and
	// zero means both lie in one plane.
	int32_t order;
	// The face continues the last one, so the band needs no edge between them.
	bool extends_last;
};

// The search for a common tangent of two outlines. The upper and lower tangents
// mirror each other through sign, back and forth.
struct TangentWalk {
	Vertex *first;
	Vertex *second;
	int32_t sign;
	Vertex *Vertex::*back;
	Vertex *Vertex::*forth;
};

// The walk over a plane that holds faces of both hulls.
struct CoplanarWalk {
	HalfEdge *edge0;
	HalfEdge *edge1;
	const HalfEdge *start0;
	const HalfEdge *start1;
	GridPoint tip0;
	GridPoint tip1;
	GridPoint along;
	WideVector normal;
	WideVector outward;
	int64_t height;
	// How far tip1 reaches past tip0, measured outward.
	int64_t lead;
};

class HullBuilder {
	PagedAllocator<Vertex> vertex_pool;
	PagedAllocator<HalfEdge> edge_pool;
	LocalVector<Vertex *> sorted;
	Vector3 cell_size;
	Vector3 cells_per_unit;
	Vector3 origin;
	Vector3::Axis short_axis = Vector3::AXIS_X;
	Vector3::Axis middle_axis = Vector3::AXIS_X;
	Vector3::Axis long_axis = Vector3::AXIS_X;
	// Counts down, so edges made by the current merge compare as not yet older.
	int32_t merge_stamp = -3;

	void _fit_grid(const Vector3 *in_points, int32_t in_count);
	void _place_vertices(const Vector3 *in_points, int32_t in_count);
	void _build_range(int32_t in_start, int32_t in_end, SubHull &out_hull);
	void _build_pair(Vertex *in_first, Vertex *in_second, SubHull &out_hull);

	HalfEdge *_new_edge_pair(Vertex *in_from, Vertex *in_to);
	void _join_two(Vertex *in_first, Vertex *in_second);
	void _remove_edge_pair(HalfEdge *in_edge);
	void _remove_edges(HalfEdge *in_from, const HalfEdge *in_until, HalfEdge *HalfEdge::*in_step);

	void _merge(SubHull &in_first, SubHull &in_second);
	bool _try_join_outlines(SubHull &in_first, SubHull &in_second, SeamSide &out_first, SeamSide &out_second);
	static void _remove_from_outline(SubHull &in_hull, Vertex *in_vertex);
	static void _walk_to_tangent(TangentWalk &in_walk);
	static void _walk_right(TangentWalk &in_walk);
	static void _walk_left(TangentWalk &in_walk);
	static void _walk_stacked(TangentWalk &in_walk);
	void _skip_vertical_faces(Vertex *&in_first, Vertex *&in_second);
	static HalfEdge *_outermost_edge(const Vertex *in_corner, const GridPoint &in_along, const WideVector &in_normal, Turn in_outward);
	static Turn _turn_between(const HalfEdge *in_prev, const HalfEdge *in_next, const GridPoint &in_s, const GridPoint &in_t);

	NextFace _find_next_face(const Vertex *in_first, const Vertex *in_second, const GridPoint &in_previous) const;
	void _wrap_band(SeamSide &in_first, SeamSide &in_second, GridPoint in_previous);
	void _add_band_edge(SeamSide &in_first, SeamSide &in_second);
	HalfEdge *_find_steepest_edge(bool in_ccw, const Vertex *in_corner, const Pivot &in_pivot, Ratio &out_steepness) const;
	void _advance(SeamSide &in_side, HalfEdge *in_steepest, HalfEdge *in_next, GridPoint &out_previous);
	void _close(SeamSide &in_side);

	void _slide_along_coplanar_faces(const Vertex *in_first, const Vertex *in_second, HalfEdge *&in_edge0, HalfEdge *&in_edge1) const;
	int64_t _climb(HalfEdge *&in_edge, GridPoint &in_tip, HalfEdge *HalfEdge::*in_turn, const CoplanarWalk &in_walk) const;
	bool _try_step_first_ahead(CoplanarWalk &in_walk) const;
	bool _try_step_second_ahead(CoplanarWalk &in_walk) const;
	bool _try_step_first_behind(CoplanarWalk &in_walk) const;
	bool _try_step_second_behind(CoplanarWalk &in_walk) const;

public:
	~HullBuilder() {
		vertex_pool.reset(true);
		edge_pool.reset(true);
	}

	// Returns one vertex of the hull. Every other one is reachable through edges.
	Vertex *build(const Vector3 *in_points, int32_t in_count);
	[[nodiscard]] Vector3 position_of(const Vertex *in_vertex) const;
};

Vertex *HullBuilder::build(const Vector3 *in_points, int32_t in_count) {
	_fit_grid(in_points, in_count);
	_place_vertices(in_points, in_count);
	SubHull hull;
	_build_range(0, in_count, hull);
	return hull.min_xy;
}

void HullBuilder::_fit_grid(const Vector3 *in_points, int32_t in_count) {
	AABB box;
	box.position = in_points[0];
	for (int32_t i = 1; i < in_count; i++) {
		box.expand_to(in_points[i]);
	}

	Vector3 step = box.size;
	long_axis = step.max_axis_index();
	short_axis = step.min_axis_index();
	middle_axis = Vector3::Axis(3 - long_axis - short_axis);

	// A negative step keeps the grid right handed after the axes are reordered.
	step /= real_t(GRID_CELLS);
	if (((middle_axis + 1) % 3) != long_axis) {
		step *= -1;
	}
	cell_size = step;
	for (int32_t axis = 0; axis < 3; axis++) {
		if (step[axis] != 0) {
			step[axis] = real_t(1) / step[axis];
		}
	}
	cells_per_unit = step;
	origin = box.position;
}

void HullBuilder::_place_vertices(const Vector3 *in_points, int32_t in_count) {
	LocalVector<GridPoint> points;
	points.resize(in_count);
	for (int32_t i = 0; i < in_count; i++) {
		const Vector3 cell = (in_points[i] - origin) * cells_per_unit;
		points[i].x = (int32_t)cell[middle_axis];
		points[i].y = (int32_t)cell[long_axis];
		points[i].z = (int32_t)cell[short_axis];
	}
	points.sort_custom<GridOrder>();

	sorted.resize(in_count);
	for (int32_t i = 0; i < in_count; i++) {
		sorted[i] = vertex_pool.alloc();
		sorted[i]->point = points[i];
	}
}

Vector3 HullBuilder::position_of(const Vertex *in_vertex) const {
	Vector3 position;
	position[middle_axis] = real_t(in_vertex->point.x);
	position[long_axis] = real_t(in_vertex->point.y);
	position[short_axis] = real_t(in_vertex->point.z);
	return position * cell_size + origin;
}

void HullBuilder::_build_range(int32_t in_start, int32_t in_end, SubHull &out_hull) {
	const int32_t count = in_end - in_start;
	if (count == 0) {
		out_hull = SubHull();
		return;
	}
	if (count == 2 && sorted[in_start]->point != sorted[in_start + 1]->point) {
		_build_pair(sorted[in_start], sorted[in_start + 1], out_hull);
		return;
	}
	if (count <= 2) {
		out_hull = single_point_hull(sorted[in_start]);
		return;
	}

	const int32_t half = in_start + count / 2;
	// Points equal to the last one of the first half would add nothing.
	const GridPoint last = sorted[half - 1]->point;
	int32_t second_start = half;
	while (second_start < in_end && sorted[second_start]->point == last) {
		second_start++;
	}
	_build_range(in_start, half, out_hull);
	SubHull second;
	_build_range(second_start, in_end, second);
	_merge(out_hull, second);
}

// The two points differ and arrive in grid order: by y, then x, then z.
void HullBuilder::_build_pair(Vertex *in_first, Vertex *in_second, SubHull &out_hull) {
	const GridPoint &a = in_first->point;
	const GridPoint &b = in_second->point;
	if (a.x == b.x && a.y == b.y) {
		// Seen from z the two points are one, so only the lower is on the outline.
		out_hull = single_point_hull(in_first);
	} else {
		in_first->ring_next = in_second;
		in_first->ring_prev = in_second;
		in_second->ring_next = in_first;
		in_second->ring_prev = in_first;
		const bool first_is_left = a.x <= b.x;
		out_hull = { first_is_left ? in_first : in_second, first_is_left ? in_second : in_first, in_first, in_second };
	}
	_join_two(in_first, in_second);
}

HalfEdge *HullBuilder::_new_edge_pair(Vertex *in_from, Vertex *in_to) {
	HULL_CHECK(in_from && in_to);
	HalfEdge *edge = edge_pool.alloc();
	HalfEdge *twin = edge_pool.alloc();
	edge->twin = twin;
	twin->twin = edge;
	edge->stamp = merge_stamp;
	twin->stamp = merge_stamp;
	edge->target = in_to;
	twin->target = in_from;
	return edge;
}

// Makes the only edge between two vertices that have none.
void HullBuilder::_join_two(Vertex *in_first, Vertex *in_second) {
	HalfEdge *edge = _new_edge_pair(in_first, in_second);
	edge->next = edge;
	edge->prev = edge;
	in_first->first_edge = edge;

	HalfEdge *twin = edge->twin;
	twin->next = twin;
	twin->prev = twin;
	in_second->first_edge = twin;
}

// Takes a half edge out of the ring of the vertex it leaves.
void detach(HalfEdge *in_edge) {
	Vertex *source = in_edge->twin->target;
	HalfEdge *next = in_edge->next;
	if (next == in_edge) {
		source->first_edge = nullptr;
		return;
	}
	next->prev = in_edge->prev;
	in_edge->prev->next = next;
	source->first_edge = next;
}

void HullBuilder::_remove_edge_pair(HalfEdge *in_edge) {
	HalfEdge *twin = in_edge->twin;
	HULL_CHECK(in_edge->target && twin->target);
	detach(in_edge);
	detach(twin);
	edge_pool.free(in_edge);
	edge_pool.free(twin);
}

void HullBuilder::_remove_edges(HalfEdge *in_from, const HalfEdge *in_until, HalfEdge *HalfEdge::*in_step) {
	for (HalfEdge *edge = in_from, *next = nullptr; edge != in_until; edge = next) {
		next = edge->*in_step;
		_remove_edge_pair(edge);
	}
}

// Joins the second hull into the first. The first is never empty.
void HullBuilder::_merge(SubHull &in_first, SubHull &in_second) {
	if (!in_second.max_xy) {
		return;
	}
	merge_stamp--;

	SeamSide first = { &HalfEdge::prev, &HalfEdge::next };
	SeamSide second = { &HalfEdge::next, &HalfEdge::prev };
	// The wrap needs a point "behind" the first face. It is made up by nudging
	// the second corner off the seam.
	GridPoint previous;
	if (_try_join_outlines(in_first, in_second, first, second)) {
		_skip_vertical_faces(first.corner, second.corner);
		previous = second.corner->point;
		previous.z++;
	} else {
		previous = second.corner->point;
		previous.x++;
	}
	_wrap_band(first, second, previous);
}

// Splices the two outlines into one along their common tangents, and sets the
// corners the band starts from. Returns false when the second hull is only a
// column standing on a point of the first, which leaves no outline to join.
bool HullBuilder::_try_join_outlines(SubHull &in_first, SubHull &in_second, SeamSide &out_first, SeamSide &out_second) {
	Vertex *top = in_first.max_yx;
	Vertex *bottom = in_second.min_yx;
	if (top->point.x == bottom->point.x && top->point.y == bottom->point.y) {
		HULL_CHECK(top->point.z < bottom->point.z);
		if (bottom->ring_prev == bottom) {
			out_first.corner = top;
			out_second.corner = bottom->first_edge ? bottom->first_edge->target : bottom;
			return false;
		}
		_remove_from_outline(in_second, bottom);
	}

	TangentWalk upper = { in_first.max_xy, in_second.max_xy, 1, &Vertex::ring_prev, &Vertex::ring_next };
	_walk_to_tangent(upper);
	TangentWalk lower = { in_first.min_xy, in_second.min_xy, -1, &Vertex::ring_next, &Vertex::ring_prev };
	_walk_to_tangent(lower);

	lower.first->ring_prev = lower.second;
	lower.second->ring_next = lower.first;
	upper.first->ring_next = upper.second;
	upper.second->ring_prev = upper.first;

	if (in_second.min_xy->point.x < in_first.min_xy->point.x) {
		in_first.min_xy = in_second.min_xy;
	}
	if (in_second.max_xy->point.x >= in_first.max_xy->point.x) {
		in_first.max_xy = in_second.max_xy;
	}
	in_first.max_yx = in_second.max_yx;

	out_first.corner = upper.first;
	out_second.corner = upper.second;
	return true;
}

bool is_left_of(const Vertex *in_vertex, const Vertex *in_other) {
	const GridPoint &a = in_vertex->point;
	const GridPoint &b = in_other->point;
	return a.x < b.x || (a.x == b.x && a.y < b.y);
}

void HullBuilder::_remove_from_outline(SubHull &in_hull, Vertex *in_vertex) {
	Vertex *before = in_vertex->ring_prev;
	Vertex *after = in_vertex->ring_next;
	before->ring_next = after;
	after->ring_prev = before;
	if (in_vertex == in_hull.min_xy) {
		in_hull.min_xy = is_left_of(after, before) ? after : before;
	}
	if (in_vertex == in_hull.max_xy) {
		in_hull.max_xy = is_left_of(before, after) ? after : before;
	}
}

void HullBuilder::_walk_to_tangent(TangentWalk &in_walk) {
	const int32_t dx = (in_walk.second->point.x - in_walk.first->point.x) * in_walk.sign;
	if (dx > 0) {
		_walk_right(in_walk);
	} else if (dx < 0) {
		_walk_left(in_walk);
	} else {
		_walk_stacked(in_walk);
	}
}

// The second outline lies to the right of the first.
void HullBuilder::_walk_right(TangentWalk &in_walk) {
	Vertex *&v0 = in_walk.first;
	Vertex *&v1 = in_walk.second;
	const int32_t sign = in_walk.sign;
	int32_t dx = (v1->point.x - v0->point.x) * sign;
	while (true) {
		const int32_t dy = v1->point.y - v0->point.y;

		Vertex *w0 = v0->*in_walk.back;
		if (w0 != v0) {
			const int32_t dx0 = (w0->point.x - v0->point.x) * sign;
			const int32_t dy0 = w0->point.y - v0->point.y;
			if (dy0 <= 0 && (dx0 == 0 || (dx0 < 0 && dy0 * dx <= dy * dx0))) {
				v0 = w0;
				dx = (v1->point.x - v0->point.x) * sign;
				continue;
			}
		}

		Vertex *w1 = v1->*in_walk.back;
		if (w1 != v1) {
			const int32_t dx1 = (w1->point.x - v1->point.x) * sign;
			const int32_t dy1 = w1->point.y - v1->point.y;
			const int32_t reach = (w1->point.x - v0->point.x) * sign;
			if (reach > 0 && dy1 < 0 && (dx1 == 0 || (dx1 < 0 && dy1 * dx < dy * dx1))) {
				v1 = w1;
				dx = reach;
				continue;
			}
		}
		return;
	}
}

// The second outline lies to the left of the first.
void HullBuilder::_walk_left(TangentWalk &in_walk) {
	Vertex *&v0 = in_walk.first;
	Vertex *&v1 = in_walk.second;
	const int32_t sign = in_walk.sign;
	int32_t dx = (v1->point.x - v0->point.x) * sign;
	while (true) {
		const int32_t dy = v1->point.y - v0->point.y;

		Vertex *w1 = v1->*in_walk.forth;
		if (w1 != v1) {
			const int32_t dx1 = (w1->point.x - v1->point.x) * sign;
			const int32_t dy1 = w1->point.y - v1->point.y;
			if (dy1 >= 0 && (dx1 == 0 || (dx1 < 0 && dy1 * dx <= dy * dx1))) {
				v1 = w1;
				dx = (v1->point.x - v0->point.x) * sign;
				continue;
			}
		}

		Vertex *w0 = v0->*in_walk.forth;
		if (w0 != v0) {
			const int32_t dx0 = (w0->point.x - v0->point.x) * sign;
			const int32_t dy0 = w0->point.y - v0->point.y;
			const int32_t reach = (v1->point.x - w0->point.x) * sign;
			if (reach < 0 && dy0 > 0 && (dx0 == 0 || (dx0 < 0 && dy0 * dx < dy * dx0))) {
				v0 = w0;
				dx = reach;
				continue;
			}
		}
		return;
	}
}

// Both ends share an x, so each slides along its own straight run of the outline.
void HullBuilder::_walk_stacked(TangentWalk &in_walk) {
	const int32_t x = in_walk.first->point.x;

	Vertex *w0 = in_walk.first;
	for (Vertex *t = w0->*in_walk.back; t != in_walk.first && t->point.x == x && t->point.y <= w0->point.y; t = t->*in_walk.back) {
		w0 = t;
	}
	in_walk.first = w0;

	Vertex *w1 = in_walk.second;
	for (Vertex *t = w1->*in_walk.forth; t != in_walk.second && t->point.x == x && t->point.y >= w1->point.y; t = t->*in_walk.forth) {
		w1 = t;
	}
	in_walk.second = w1;
}

// Which way it is from one edge of a vertex to an edge next to it in the ring.
Turn HullBuilder::_turn_between(const HalfEdge *in_prev, const HalfEdge *in_next, const GridPoint &in_s, const GridPoint &in_t) {
	HULL_CHECK(in_prev->twin->target == in_next->twin->target);
	if (in_prev->next != in_next) {
		return in_prev->prev == in_next ? Turn::CLOCKWISE : Turn::NONE;
	}
	if (in_prev->prev != in_next) {
		return Turn::COUNTER_CLOCKWISE;
	}
	// A ring of two edges is next both ways round, so the geometry decides.
	const GridPoint corner = in_next->twin->target->point;
	const WideVector normal = (in_prev->target->point - corner).cross(in_next->target->point - corner);
	HULL_CHECK(!normal.is_zero());
	const int64_t facing = in_t.cross(in_s).dot(normal);
	HULL_CHECK(facing != 0);
	return facing > 0 ? Turn::COUNTER_CLOCKWISE : Turn::CLOCKWISE;
}

// The furthest edge of the corner that lies in the vertical plane of the seam.
HalfEdge *HullBuilder::_outermost_edge(const Vertex *in_corner, const GridPoint &in_along, const WideVector &in_normal, Turn in_outward) {
	const WideVector away = in_along.cross(in_normal);
	const GridPoint down(0, 0, -1);
	HalfEdge *found = nullptr;
	HalfEdge *edge = in_corner->first_edge;
	if (!edge) {
		return nullptr;
	}
	do {
		const GridPoint step = edge->target->point - in_corner->point;
		const int64_t side = step.dot(in_normal);
		HULL_CHECK(side <= 0);
		if (side == 0 && step.dot(away) > 0 && (!found || _turn_between(found, edge, in_along, down) == in_outward)) {
			found = edge;
		}
		edge = edge->next;
	} while (edge != in_corner->first_edge);
	return found;
}

// When the hulls already have faces in the plane the band would start in, the
// band starts from the far corners of those faces.
void HullBuilder::_skip_vertical_faces(Vertex *&in_first, Vertex *&in_second) {
	const GridPoint along = in_second->point - in_first->point;
	const WideVector normal = GridPoint(0, 0, -1).cross(along);
	HULL_CHECK(!along.cross(normal).is_zero());

	HalfEdge *edge0 = _outermost_edge(in_first, along, normal, Turn::CLOCKWISE);
	HalfEdge *edge1 = _outermost_edge(in_second, along, normal, Turn::COUNTER_CLOCKWISE);
	if (!edge0 && !edge1) {
		return;
	}
	_slide_along_coplanar_faces(in_first, in_second, edge0, edge1);
	if (edge0) {
		in_first = edge0->target;
	}
	if (edge1) {
		in_second = edge1->target;
	}
}

void HullBuilder::_add_band_edge(SeamSide &in_first, SeamSide &in_second) {
	HalfEdge *band = _new_edge_pair(in_first.corner, in_second.corner);
	in_first.add_pending(band);
	in_second.add_pending(band->twin);
}

NextFace HullBuilder::_find_next_face(const Vertex *in_first, const Vertex *in_second, const GridPoint &in_previous) const {
	Pivot pivot;
	pivot.along = in_second->point - in_first->point;
	pivot.behind = (in_previous - in_first->point).cross(pivot.along);
	pivot.across = pivot.along.cross(pivot.behind);

	Ratio steepness0(0, 0);
	HalfEdge *steepest0 = _find_steepest_edge(false, in_first, pivot, steepness0);
	Ratio steepness1(0, 0);
	HalfEdge *steepest1 = _find_steepest_edge(true, in_second, pivot, steepness1);

	const int32_t order = !steepest0 ? 1 : (!steepest1 ? -1 : steepness0.compare(steepness1));
	const bool extends_last = (order >= 0 ? steepness1 : steepness0).is_minus_infinity();
	return { steepest0, steepest1, order, extends_last };
}

// Wraps faces around the seam, one edge of the band at a time, until it is back
// at the corners it started from.
void HullBuilder::_wrap_band(SeamSide &in_first, SeamSide &in_second, GridPoint in_previous) {
	const Vertex *start0 = in_first.corner;
	const Vertex *start1 = in_second.corner;
	bool at_start = true;

	while (true) {
		const NextFace face = _find_next_face(in_first.corner, in_second.corner, in_previous);
		if (!face.steepest0 && !face.steepest1) {
			// Both hulls are single points.
			_join_two(in_first.corner, in_second.corner);
			return;
		}
		if (at_start || !face.extends_last) {
			_add_band_edge(in_first, in_second);
		}

		HalfEdge *next0 = face.steepest0;
		HalfEdge *next1 = face.steepest1;
		if (face.order == 0) {
			_slide_along_coplanar_faces(in_first.corner, in_second.corner, next0, next1);
		}
		if (face.order >= 0 && next1) {
			_advance(in_second, face.steepest1, next1, in_previous);
		}
		if (face.order <= 0 && next0) {
			_advance(in_first, face.steepest0, next0, in_previous);
		}

		if (in_first.corner == start0 && in_second.corner == start1) {
			_close(in_first);
			_close(in_second);
			return;
		}
		at_start = false;
	}
}

// Of the older edges at a corner, the one whose face with the seam turns least
// from the face wrapped last.
HalfEdge *HullBuilder::_find_steepest_edge(bool in_ccw, const Vertex *in_corner, const Pivot &in_pivot, Ratio &out_steepness) const {
	HalfEdge *steepest = nullptr;
	HalfEdge *next = in_corner->first_edge;
	if (!next) {
		return nullptr;
	}
	do {
		HalfEdge *edge = next;
		next = edge->next;
		// Edges made by this merge belong to the band, not to the hull.
		if (edge->stamp <= merge_stamp) {
			continue;
		}
		const GridPoint step = edge->target->point - in_corner->point;
		const Ratio cotangent(step.dot(in_pivot.across), step.dot(in_pivot.behind));
		if (cotangent.is_undefined()) {
			HULL_CHECK(in_ccw ? (step.dot(in_pivot.along) < 0) : (step.dot(in_pivot.along) > 0));
			continue;
		}
		const int32_t order = steepest ? cotangent.compare(out_steepness) : -1;
		if (order < 0 || (order == 0 && in_ccw == (_turn_between(steepest, edge, in_pivot.along, step) == Turn::COUNTER_CLOCKWISE))) {
			out_steepness = cotangent;
			steepest = edge;
		}
	} while (next != in_corner->first_edge);
	return steepest;
}

// Moves one side to the far end of in_next. The edges now inside the hull go, and
// the waiting band edges join the ring of the corner left behind.
void HullBuilder::_advance(SeamSide &in_side, HalfEdge *in_steepest, HalfEdge *in_next, GridPoint &out_previous) {
	if (in_side.arrived_by) {
		_remove_edges(in_side.arrived_by->*in_side.forward, in_steepest, in_side.forward);
	}

	// A side that has not moved yet always has the first band edge waiting.
	if (in_side.pending_tail) {
		if (in_side.arrived_by) {
			in_side.join(in_side.arrived_by, in_side.pending_head);
		} else {
			in_side.join(in_steepest->*in_side.backward, in_side.pending_head);
			in_side.first_new = in_side.pending_head;
		}
		in_side.join(in_side.pending_tail, in_steepest);
		in_side.pending_head = nullptr;
		in_side.pending_tail = nullptr;
	}

	out_previous = in_side.corner->point;
	in_side.corner = in_next->target;
	in_side.arrived_by = in_next->twin;
}

// Finishes the ring of the corner the band started from.
void HullBuilder::_close(SeamSide &in_side) {
	if (!in_side.arrived_by) {
		in_side.join(in_side.pending_tail, in_side.pending_head);
		in_side.corner->first_edge = in_side.pending_tail;
		return;
	}
	_remove_edges(in_side.arrived_by->*in_side.forward, in_side.first_new, in_side.forward);
	if (in_side.pending_tail) {
		in_side.join(in_side.arrived_by, in_side.pending_head);
		in_side.join(in_side.pending_tail, in_side.first_new);
	}
}

// Two hulls can have faces in one plane. The seam then moves out to the corners
// where the two faces share a tangent. Null edges mean a side stayed put.
void HullBuilder::_slide_along_coplanar_faces(const Vertex *in_first, const Vertex *in_second, HalfEdge *&in_edge0, HalfEdge *&in_edge1) const {
	CoplanarWalk walk;
	walk.edge0 = in_edge0;
	walk.edge1 = in_edge1;
	walk.start0 = in_edge0;
	walk.start1 = in_edge1;
	walk.tip0 = in_edge0 ? in_edge0->target->point : in_first->point;
	walk.tip1 = in_edge1 ? in_edge1->target->point : in_second->point;
	walk.along = in_second->point - in_first->point;
	walk.normal = ((in_edge0 ? in_edge0 : in_edge1)->target->point - in_first->point).cross(walk.along);
	walk.height = in_first->point.dot(walk.normal);
	HULL_CHECK(!in_edge1 || in_edge1->target->point.dot(walk.normal) == walk.height);
	walk.outward = walk.along.cross(walk.normal);
	HULL_CHECK(!walk.outward.is_zero());

	const int64_t reach0 = _climb(walk.edge0, walk.tip0, &HalfEdge::prev, walk);
	const int64_t reach1 = _climb(walk.edge1, walk.tip1, &HalfEdge::next, walk);
	walk.lead = reach1 - reach0;

	if (walk.lead > 0) {
		while (_try_step_first_ahead(walk) || _try_step_second_ahead(walk)) {
		}
	} else if (walk.lead < 0) {
		while (_try_step_second_behind(walk) || _try_step_first_behind(walk)) {
		}
	}
	in_edge0 = walk.edge0;
	in_edge1 = walk.edge1;
}

// Follows the older boundary of the shared plane while it keeps going outward,
// and returns how far out it got.
int64_t HullBuilder::_climb(HalfEdge *&in_edge, GridPoint &in_tip, HalfEdge *HalfEdge::*in_turn, const CoplanarWalk &in_walk) const {
	int64_t reach = in_tip.dot(in_walk.outward);
	while (in_edge) {
		HalfEdge *edge = in_edge->twin->*in_turn;
		if (edge->target->point.dot(in_walk.normal) < in_walk.height) {
			break;
		}
		HULL_CHECK(edge->target->point.dot(in_walk.normal) == in_walk.height);
		if (edge->stamp == merge_stamp || edge->target->point.dot(in_walk.outward) <= reach) {
			break;
		}
		reach = edge->target->point.dot(in_walk.outward);
		in_edge = edge;
		in_tip = edge->target->point;
	}
	return reach;
}

bool HullBuilder::_try_step_first_ahead(CoplanarWalk &in_walk) const {
	if (!in_walk.edge0) {
		return false;
	}
	HalfEdge *edge = in_walk.edge0->next->twin;
	if (edge->stamp <= merge_stamp) {
		return false;
	}
	const GridPoint step = edge->target->point - in_walk.tip0;
	const int64_t run = step.dot(in_walk.outward);
	const int64_t rise = step.dot(in_walk.along);
	const Ratio seam((in_walk.tip1 - in_walk.tip0).dot(in_walk.along), in_walk.lead);
	const bool better = run == 0 ? rise < 0 : (run < 0 && Ratio(rise, run).compare(seam) >= 0);
	if (!better) {
		return false;
	}
	in_walk.tip0 = edge->target->point;
	in_walk.lead = (in_walk.tip1 - in_walk.tip0).dot(in_walk.outward);
	in_walk.edge0 = in_walk.edge0 == in_walk.start0 ? nullptr : edge;
	return true;
}

bool HullBuilder::_try_step_second_ahead(CoplanarWalk &in_walk) const {
	if (!in_walk.edge1) {
		return false;
	}
	HalfEdge *edge = in_walk.edge1->twin->next;
	if (edge->stamp <= merge_stamp) {
		return false;
	}
	const GridPoint step = edge->target->point - in_walk.tip1;
	if (step.dot(in_walk.normal) != 0) {
		HULL_CHECK(in_walk.edge1 == in_walk.start1 && step.dot(in_walk.normal) < 0);
		return false;
	}
	const int64_t run = step.dot(in_walk.outward);
	const int64_t rise = step.dot(in_walk.along);
	const int64_t lead = (edge->target->point - in_walk.tip0).dot(in_walk.outward);
	const Ratio seam((in_walk.tip1 - in_walk.tip0).dot(in_walk.along), in_walk.lead);
	const bool better = lead > 0 && (run == 0 ? rise < 0 : (run < 0 && Ratio(rise, run).compare(seam) > 0));
	if (!better) {
		return false;
	}
	in_walk.edge1 = edge;
	in_walk.tip1 = edge->target->point;
	in_walk.lead = lead;
	return true;
}

bool HullBuilder::_try_step_second_behind(CoplanarWalk &in_walk) const {
	if (!in_walk.edge1) {
		return false;
	}
	HalfEdge *edge = in_walk.edge1->prev->twin;
	if (edge->stamp <= merge_stamp) {
		return false;
	}
	const GridPoint step = edge->target->point - in_walk.tip1;
	const int64_t run = step.dot(in_walk.outward);
	const int64_t rise = step.dot(in_walk.along);
	const Ratio seam((in_walk.tip1 - in_walk.tip0).dot(in_walk.along), in_walk.lead);
	const bool better = run == 0 ? rise > 0 : (run < 0 && Ratio(rise, run).compare(seam) <= 0);
	if (!better) {
		return false;
	}
	in_walk.tip1 = edge->target->point;
	in_walk.lead = (in_walk.tip1 - in_walk.tip0).dot(in_walk.outward);
	in_walk.edge1 = in_walk.edge1 == in_walk.start1 ? nullptr : edge;
	return true;
}

bool HullBuilder::_try_step_first_behind(CoplanarWalk &in_walk) const {
	if (!in_walk.edge0) {
		return false;
	}
	HalfEdge *edge = in_walk.edge0->twin->prev;
	if (edge->stamp <= merge_stamp) {
		return false;
	}
	const GridPoint step = edge->target->point - in_walk.tip0;
	if (step.dot(in_walk.normal) != 0) {
		HULL_CHECK(in_walk.edge0 == in_walk.start0 && step.dot(in_walk.normal) < 0);
		return false;
	}
	const int64_t run = step.dot(in_walk.outward);
	const int64_t rise = step.dot(in_walk.along);
	const int64_t lead = (in_walk.tip1 - edge->target->point).dot(in_walk.outward);
	const Ratio seam((in_walk.tip1 - in_walk.tip0).dot(in_walk.along), in_walk.lead);
	const bool better = lead < 0 && (run == 0 ? rise > 0 : (run < 0 && Ratio(rise, run).compare(seam) < 0));
	if (!better) {
		return false;
	}
	in_walk.edge0 = edge;
	in_walk.tip0 = edge->target->point;
	in_walk.lead = lead;
	return true;
}

// The hull as flat arrays. Half edges are linked by their index.
struct CopiedEdge {
	int32_t next; // The next edge out of the same vertex, clockwise.
	int32_t twin;
	int32_t target;
};

struct CopiedHull {
	LocalVector<Vector3> vertices;
	LocalVector<CopiedEdge> edges;
	// One edge of each face.
	LocalVector<int32_t> faces;

	[[nodiscard]] int32_t next_around_face(int32_t in_edge) const {
		return edges[edges[in_edge].twin].next;
	}
};

int32_t claim_index(Vertex *in_vertex, LocalVector<Vertex *> &in_order) {
	if (in_vertex->output_index < 0) {
		in_vertex->output_index = in_order.size();
		in_order.push_back(in_vertex);
	}
	return in_vertex->output_index;
}

// Copies the ring of edges of one vertex, adding both halves of the new ones.
void copy_ring(int32_t in_vertex, LocalVector<Vertex *> &in_order, CopiedHull &out_hull) {
	HalfEdge *first = in_order[in_vertex]->first_edge;
	if (!first) {
		return;
	}
	int32_t first_copy = -1;
	int32_t previous = -1;
	HalfEdge *edge = first;
	do {
		if (edge->stamp < 0) {
			const int32_t at = out_hull.edges.size();
			edge->stamp = at;
			edge->twin->stamp = at + 1;
			out_hull.edges.push_back({ 0, at + 1, claim_index(edge->target, in_order) });
			out_hull.edges.push_back({ 0, at, in_vertex });
		}
		if (previous >= 0) {
			out_hull.edges[edge->stamp].next = previous;
		} else {
			first_copy = edge->stamp;
		}
		previous = edge->stamp;
		edge = edge->next;
	} while (edge != first);
	out_hull.edges[first_copy].next = previous;
}

// Records one edge for each face met round this vertex, and clears the stamps of
// the face's edges so it is not recorded twice.
void collect_faces(const Vertex *in_vertex, CopiedHull &out_hull) {
	HalfEdge *first = in_vertex->first_edge;
	if (!first) {
		return;
	}
	HalfEdge *edge = first;
	do {
		if (edge->stamp >= 0) {
			out_hull.faces.push_back(edge->stamp);
			HalfEdge *around = edge;
			do {
				around->stamp = -1;
				around = around->twin->prev;
			} while (around != edge);
		}
		edge = edge->next;
	} while (edge != first);
}

void copy_hull(const HullBuilder &in_builder, Vertex *in_start, CopiedHull &out_hull) {
	LocalVector<Vertex *> order;
	claim_index(in_start, order);
	for (uint32_t i = 0; i < order.size(); i++) {
		out_hull.vertices.push_back(in_builder.position_of(order[i]));
		copy_ring(i, order, out_hull);
	}
	for (const Vertex *vertex : order) {
		collect_faces(vertex, out_hull);
	}
}

// Sets, for every half edge, the face it runs round.
void find_faces_of_edges(const CopiedHull &in_hull, LocalVector<int32_t> &out_face_of) {
	out_face_of.resize(in_hull.edges.size());
	for (int32_t &face : out_face_of) {
		face = -1;
	}
	for (uint32_t i = 0; i < in_hull.faces.size(); i++) {
		int32_t edge = in_hull.faces[i];
		do {
			out_face_of[edge] = i;
			edge = in_hull.next_around_face(edge);
		} while (edge != in_hull.faces[i]);
	}
}

// Writes each edge once, with the faces on its two sides.
void write_edges(const CopiedHull &in_hull, Geometry3D::MeshData &out_mesh) {
	LocalVector<int32_t> face_of;
	find_faces_of_edges(in_hull, face_of);

	out_mesh.edges.resize(in_hull.edges.size() / 2);
	AHashMap<uint64_t, int32_t> written(in_hull.edges.size() * 4);
	uint32_t count = 0;
	for (uint32_t i = 0; i < in_hull.edges.size(); i++) {
		CONTINUE_IF(face_of[i] == -1);

		const uint32_t a = in_hull.edges[in_hull.edges[i].twin].target;
		const uint32_t b = in_hull.edges[i].target;
		// The half that runs from the lower vertex makes the edge. The other half
		// only adds its face.
		const uint64_t key = ((uint64_t)MIN(a, b) << 32) | MAX(a, b);
		if (a < b) {
			BREAK_IF(count >= (uint32_t)out_mesh.edges.size());
			out_mesh.edges[count].vertex_a = a;
			out_mesh.edges[count].vertex_b = b;
			out_mesh.edges[count].face_a = face_of[i];
			out_mesh.edges[count].face_b = -1;
			written.insert(key, count);
			count++;
			continue;
		}
		const int32_t *index = written.getptr(key);
		if (!index) {
			PRINT_ERROR("Invalid edge");
		} else {
			out_mesh.edges[*index].face_b = face_of[i];
		}
	}

	if (count != (uint32_t)out_mesh.edges.size()) {
		PRINT_ERROR("Invalid edge count.");
	}
}

void write_faces(const CopiedHull &in_hull, Geometry3D::MeshData &out_mesh) {
	out_mesh.faces.resize(in_hull.faces.size());
	for (uint32_t i = 0; i < in_hull.faces.size(); i++) {
		Geometry3D::MeshData::Face &face = out_mesh.faces[i];
		int32_t edge = in_hull.faces[i];
		do {
			face.indices.push_back(in_hull.edges[edge].target);
			edge = in_hull.next_around_face(edge);
		} while (edge != in_hull.faces[i]);

		// The walk runs counter-clockwise and meshes wind clockwise. The first
		// index stays put.
		for (uint32_t left = 1, right = face.indices.size() - 1; left < right; left++, right--) {
			SWAP(face.indices[left], face.indices[right]);
		}

		if (face.indices.size() >= 3) {
			face.plane = Plane(out_mesh.vertices[face.indices[0]], out_mesh.vertices[face.indices[1]], out_mesh.vertices[face.indices[2]]);
		} else {
			PRINT_WARNING("Too few vertices per face.");
		}
	}
}

} // namespace

Error ConvexHullComputer::convex_hull(const Vector<Vector3> &in_points, Geometry3D::MeshData &out_mesh) {
	out_mesh = Geometry3D::MeshData();
	if (in_points.is_empty()) {
		return FAILED;
	}

	HullBuilder builder;
	Vertex *start = builder.build(in_points.ptr(), in_points.size());
	CopiedHull hull;
	copy_hull(builder, start, hull);

	out_mesh.vertices = hull.vertices;
	write_edges(hull, out_mesh);
	write_faces(hull, out_mesh);
	return OK;
}

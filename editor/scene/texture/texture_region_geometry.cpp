/**************************************************************************/
/*  texture_region_geometry.cpp                                           */

#include "texture_region_geometry.h"

#include "core/math/math_funcs.h"

namespace TextureRegionGeometry {

namespace {

// Merges every other island within a pixel of p_island into it. Growing can reach more.
void absorb_touching(List<Rect2> &r_islands, Rect2 &r_island) {
	bool grew = true;
	while (grew) {
		grew = false;
		List<Rect2>::Element *E = r_islands.front();
		while (E) {
			List<Rect2>::Element *next = E->next();
			const Rect2 other = E->get();
			if (other != r_island && r_island.grow(1).intersects(other)) {
				r_island.expand_to(other.position);
				r_island.expand_to(other.position + other.size);
				r_islands.erase(E);
				grew = true;
			}
			E = next;
		}
	}
}

} // namespace

void get_corners(const Rect2 &p_rect, Vector2 (&r_corners)[4]) {
	r_corners[0] = p_rect.position;
	r_corners[1] = p_rect.position + Vector2(p_rect.size.x, 0);
	r_corners[2] = p_rect.position + p_rect.size;
	r_corners[3] = p_rect.position + Vector2(0, p_rect.size.y);
}

real_t margin_line(const Rect2 &p_region, int p_margin, real_t p_width) {
	const Point2 edge = p_margin % 2 == 0 ? p_region.position : p_region.get_end();
	return edge[margin_axis(p_margin)] + margin_sign(p_margin) * p_width;
}

real_t margin_width_at(const Rect2 &p_region, int p_margin, const Point2 &p_point) {
	const Point2 edge = p_margin % 2 == 0 ? p_region.position : p_region.get_end();
	const int axis = margin_axis(p_margin);
	return margin_sign(p_margin) * (p_point[axis] - edge[axis]);
}

int find_margin(const Rect2 &p_region, const float (&p_widths)[MARGIN_COUNT], const Point2 &p_point, real_t p_reach) {
	for (int i = 0; i < MARGIN_COUNT; i++) {
		if (Math::abs(p_point[margin_axis(i)] - margin_line(p_region, i, p_widths[i])) <= p_reach) {
			return i;
		}
	}
	return -1;
}

Vector2 handle_unit(int p_handle) {
	static const Vector2 UNITS[HANDLE_COUNT] = {
		Vector2(0, 0),
		Vector2(0.5, 0),
		Vector2(1, 0),
		Vector2(1, 0.5),
		Vector2(1, 1),
		Vector2(0.5, 1),
		Vector2(0, 1),
		Vector2(0, 0.5),
	};
	return UNITS[p_handle];
}

int find_handle(const Rect2 &p_region, const Point2 &p_point, real_t p_outset, real_t p_radius) {
	for (int i = 0; i < HANDLE_COUNT; i++) {
		const Vector2 unit = handle_unit(i);
		// The unit maps to -1, 0 or 1, which pushes the handle away from the region.
		const Point2 handle = p_region.position + p_region.size * unit + (unit * 2 - Vector2(1, 1)) * p_outset;
		if (p_point.distance_to(handle) <= p_radius) {
			return i;
		}
	}
	return -1;
}

Point2 SnapGrid::snap(const Point2 &p_point) const {
	Point2 result;
	for (int axis = 0; axis < 2; axis++) {
		result[axis] = Math::snap_scalar_separation(offset[axis], step[axis], p_point[axis], separation[axis]);
	}
	return result;
}

int add_opaque_pixel(List<Rect2> &r_islands, int p_x, int p_y) {
	for (Rect2 &island : r_islands) {
		if (!island.grow(1.5).has_point(Point2(p_x, p_y))) {
			continue;
		}
		island.expand_to(Point2(p_x, p_y));
		island.expand_to(Point2(p_x + 1, p_y + 1));
		// The rest of this island's row needs no look. Read before merging widens it.
		const int right = island.position.x + island.size.x - 1;
		absorb_touching(r_islands, island);
		return right;
	}
	r_islands.push_back(Rect2(p_x, p_y, 1, 1));
	return p_x;
}

} // namespace TextureRegionGeometry

/**************************************************************************/
/*  texture_region_geometry.h                                             */

#pragma once

#include "core/containers/list.h"
#include "core/math/rect2.h"
#include "core/math/vector2i.h"

// The pure rules of the region editor: handles, margins, slicing and resizing.
namespace TextureRegionGeometry {

// Resize handles run clockwise from the top left corner.
inline constexpr int HANDLE_COUNT = 8;
inline constexpr int MARGIN_COUNT = 4;

// Every margin array in the editor is in this order.
inline constexpr Side MARGIN_SIDES[MARGIN_COUNT] = { SIDE_TOP, SIDE_BOTTOM, SIDE_LEFT, SIDE_RIGHT };

// The axis a margin is measured along.
[[nodiscard]] inline int margin_axis(int p_margin) {
	return p_margin < 2 ? Vector2::AXIS_Y : Vector2::AXIS_X;
}

// Top and left margins grow forwards. Bottom and right margins grow backwards.
[[nodiscard]] inline real_t margin_sign(int p_margin) {
	return p_margin % 2 == 0 ? 1 : -1;
}

// Corners clockwise from the top left.
void get_corners(const Rect2 &p_rect, Vector2 (&r_corners)[4]);

// The coordinate of a margin line on its axis.
[[nodiscard]] real_t margin_line(const Rect2 &p_region, int p_margin, real_t p_width);

// The margin width that would put its line through p_point.
[[nodiscard]] real_t margin_width_at(const Rect2 &p_region, int p_margin, const Point2 &p_point);

// The first margin line within p_reach of p_point, or -1.
[[nodiscard]] int find_margin(const Rect2 &p_region, const float (&p_widths)[MARGIN_COUNT], const Point2 &p_point, real_t p_reach);

// Where a handle sits, as a fraction of the region's size.
[[nodiscard]] Vector2 handle_unit(int p_handle);

// The first handle within p_radius of p_point, or -1. Handles sit p_outset outside the region.
[[nodiscard]] int find_handle(const Rect2 &p_region, const Point2 &p_point, real_t p_outset, real_t p_radius);

struct SnapGrid {
	Vector2 offset;
	Vector2 step;
	Vector2 separation;

	[[nodiscard]] Point2 snap(const Point2 &p_point) const;
};

struct HandleDrag {
	Rect2 start;
	int handle = 0;
	bool keep_ratio = false;
	bool from_center = false;
};

// The region after dragging a handle to p_cursor. p_snap rounds the point that keeps the ratio.
template <typename Snap>
[[nodiscard]] Rect2 resize_by_handle(const HandleDrag &p_drag, Point2 p_cursor, const Snap &p_snap) {
	const Vector2 unit = handle_unit(p_drag.handle);
	// The opposite side stays put, as it does when scaling in the canvas editor.
	const Point2 pivot = p_drag.start.position + p_drag.start.size * Vector2(unit.x == 0, unit.y == 0);
	const Point2 center = p_drag.start.get_center();
	// An edge handle stretches only its own axis, unless the ratio is kept.
	const bool lock_x = !p_drag.keep_ratio && unit.x == 0.5;
	const bool lock_y = !p_drag.keep_ratio && unit.y == 0.5;

	Rect2 result(pivot, Size2());
	if (p_drag.keep_ratio) {
		const Vector2 reach = p_cursor - pivot;
		const Vector2 scale = reach.abs() / p_drag.start.size;
		const float factor = MAX(scale.x, scale.y);
		p_cursor = p_snap(pivot + p_drag.start.size * factor * reach.sign());
	} else if (lock_x) {
		result.size.x = p_drag.start.size.x;
		p_cursor.x = center.x;
	} else if (lock_y) {
		result.size.y = p_drag.start.size.y;
		p_cursor.y = center.y;
	}

	if (p_drag.from_center) {
		const Point2 mirrored = center + (center - p_cursor);
		result.position = Point2(lock_x ? result.position.x : mirrored.x, lock_y ? result.position.y : mirrored.y);
	}
	result.expand_to(p_cursor);
	return result;
}

// Adds an opaque pixel to the island it touches, or starts a new one.
// Returns the column to carry on scanning from.
[[nodiscard]] int add_opaque_pixel(List<Rect2> &r_islands, int p_x, int p_y);

// One rect around each separate blob of opaque pixels.
template <typename IsOpaque>
void find_islands(const Size2i &p_size, const IsOpaque &p_is_opaque, List<Rect2> &r_islands) {
	for (int y = 0; y < p_size.height; y++) {
		for (int x = 0; x < p_size.width; x++) {
			if (p_is_opaque(x, y)) {
				x = add_opaque_pixel(r_islands, x, y);
			}
		}
	}
}

} // namespace TextureRegionGeometry

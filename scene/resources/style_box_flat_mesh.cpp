/**************************************************************************/
/*  style_box_flat_mesh.cpp                                               */

#include "style_box_flat_mesh.h"

#include "systems/rendering/rendering_system.h"

#include <cfloat> // FLT_EPSILON

namespace {

// Corners run clockwise from the top left.
const Vector2 BOX_CORNER_UNIT[4] = { Vector2(0, 0), Vector2(1, 0), Vector2(1, 1), Vector2(0, 1) };
const Vector2 BOX_CORNER_INWARD[4] = { Vector2(1, 1), Vector2(-1, 1), Vector2(-1, -1), Vector2(1, -1) };
const Side BOX_CORNER_VERTICAL_SIDE[4] = { SIDE_LEFT, SIDE_RIGHT, SIDE_RIGHT, SIDE_LEFT };
const Side BOX_CORNER_HORIZONTAL_SIDE[4] = { SIDE_TOP, SIDE_TOP, SIDE_BOTTOM, SIDE_BOTTOM };

// The corner arcs of a rect set inside a frame. Each radius loses the border
// between the two rects, then squashes so that the arcs still fit.
class BoxArcs {
	// How much of each radius is left along x and y.
	void _fit_scale(const Size2 &in_size, const real_t *in_border);

public:
	real_t radius[4];
	Point2 scale[4];
	Point2 center[4];

	BoxArcs(const Rect2 &in_frame, const Rect2 &in_rect, const real_t *in_frame_radius);
};

BoxArcs::BoxArcs(const Rect2 &in_frame, const Rect2 &in_rect, const real_t *in_frame_radius) {
	real_t border[4];
	border[SIDE_LEFT] = in_rect.position.x - in_frame.position.x;
	border[SIDE_TOP] = in_rect.position.y - in_frame.position.y;
	border[SIDE_RIGHT] = in_frame.size.width - in_rect.size.width - border[SIDE_LEFT];
	border[SIDE_BOTTOM] = in_frame.size.height - in_rect.size.height - border[SIDE_TOP];

	for (int i = 0; i < 4; i++) {
		radius[i] = MAX(in_frame_radius[i] - MIN(border[i], border[(i + 1) % 4]), 0);
	}
	_fit_scale(in_rect.size, border);
	for (int i = 0; i < 4; i++) {
		const Point2 corner = in_rect.position + in_rect.size * BOX_CORNER_UNIT[i];
		center[i] = corner + BOX_CORNER_INWARD[i] * radius[i] * scale[i];
	}
}

void BoxArcs::_fit_scale(const Size2 &in_size, const real_t *in_border) {
	// How far the two corners on each side overrun it.
	const real_t overflow[4] = {
		-MIN(0, in_size.y - radius[CORNER_TOP_LEFT] - radius[CORNER_BOTTOM_LEFT]),
		-MIN(0, in_size.x - radius[CORNER_TOP_LEFT] - radius[CORNER_TOP_RIGHT]),
		-MIN(0, in_size.y - radius[CORNER_TOP_RIGHT] - radius[CORNER_BOTTOM_RIGHT]),
		-MIN(0, in_size.x - radius[CORNER_BOTTOM_LEFT] - radius[CORNER_BOTTOM_RIGHT]),
	};

	// Each side's part of the two borders on its axis.
	real_t share[4];
	for (int side = 0; side < 4; side++) {
		const real_t total = in_border[side] + in_border[(side + 2) % 4];
		share[side] = total > 0 ? in_border[side] / total : 0;
	}

	// A corner gives up its part of the overflow, up to its whole radius. What
	// it cannot give falls to its two neighbors.
	Point2 reduced[4];
	Point2 leftover[4];
	for (int i = 0; i < 4; i++) {
		const Side vertical = BOX_CORNER_VERTICAL_SIDE[i];
		const Side horizontal = BOX_CORNER_HORIZONTAL_SIDE[i];
		reduced[i] = Point2(radius[i], radius[i]) - Point2(overflow[horizontal] * share[vertical], overflow[vertical] * share[horizontal]);
		leftover[i] = -reduced[i].minf(0);
	}

	for (int i = 0; i < 4; i++) {
		const int previous = (i + 3) % 4;
		const int next = (i + 1) % 4;
		const Point2 fitted = (reduced[i] - leftover[previous] - leftover[next]).maxf(0);
		// What the neighbors could not absorb either is left out of the ratio.
		const Point2 unshrinkable = (leftover[next] + leftover[previous] - fitted).maxf(0);
		scale[i] = fitted / (Point2(radius[i], radius[i]) - unshrinkable).maxf(FLT_EPSILON);
	}
}

struct BoxSkew {
	Vector2 amount;
	Point2 pivot;
};

// Where a step along one of the arcs lands once skewed around the pivot.
Vector2 box_arc_point(const BoxArcs &in_arcs, int in_corner, double in_turns, const BoxSkew &in_skew) {
	const real_t quarter_turn = Math::PI / 2.0;
	const real_t angle = (in_corner + in_turns) * quarter_turn + Math::PI;
	const real_t x = in_arcs.radius[in_corner] * Math::cos(angle) * in_arcs.scale[in_corner].x + in_arcs.center[in_corner].x;
	const real_t y = in_arcs.radius[in_corner] * Math::sin(angle) * in_arcs.scale[in_corner].y + in_arcs.center[in_corner].y;
	const float x_skew = -in_skew.amount.x * (y - in_skew.pivot.y);
	const float y_skew = -in_skew.amount.y * (x - in_skew.pivot.x);
	return Vector2(x + x_skew, y + y_skew);
}

} //namespace

StyleBoxFlatMesh::StyleBoxFlatMesh(const real_t *in_radius, int in_corner_detail, const Vector2 &in_skew) {
	skew = in_skew;
	for (int i = 0; i < 4; i++) {
		radius[i] = in_radius[i];
		if (in_radius[i] > 0) {
			detail = in_corner_detail;
		}
	}
}

void StyleBoxFlatMesh::add_ring(const Rect2 &in_outer, const Rect2 &in_inner, const Color &in_inner_color, const Color &in_outer_color) {
	const BoxArcs outer(frame, in_outer, radius);
	const BoxArcs inner(frame, in_inner, radius);
	const BoxSkew bend = { skew, frame.get_center() };

	const int first = points.size();
	const int count = (detail + 1) * 8;
	points.resize(first + count);
	colors.resize(first + count);
	Vector2 *point = points.ptrw() + first;
	Color *color = colors.ptrw() + first;
	for (int corner = 0; corner < 4; corner++) {
		for (int step = 0; step <= detail; step++) {
			const double turns = step / (double)detail;
			*point++ = box_arc_point(inner, corner, turns, bend);
			*point++ = box_arc_point(outer, corner, turns, bend);
			*color++ = in_inner_color;
			*color++ = in_outer_color;
		}
	}

	const int first_index = indices.size();
	indices.resize(first_index + count * 3);
	int *index = indices.ptrw() + first_index;
	for (int i = 0; i < count; i++) {
		*index++ = first + i;
		*index++ = first + (i + 2) % count;
		*index++ = first + (i + 1) % count;
	}
}

void StyleBoxFlatMesh::add_fill(const Rect2 &in_rect, const Color &in_color) {
	const BoxArcs arcs(frame, in_rect, radius);
	const BoxSkew bend = { skew, frame.get_center() };

	const int first = points.size();
	const int count = (detail + 1) * 4;
	points.resize(first + count);
	colors.resize(first + count);
	Vector2 *point = points.ptrw() + first;
	Color *color = colors.ptrw() + first;
	for (int corner = 0; corner < 4; corner++) {
		for (int step = 0; step <= detail; step++) {
			*point++ = box_arc_point(arcs, corner, step / (double)detail, bend);
			*color++ = in_color;
		}
	}

	// Upright stripes of two triangles, joining one half of the outline to the other.
	const int stripes = count / 2 - 1;
	const int last = first + count - 1;
	const int first_index = indices.size();
	indices.resize(first_index + stripes * 6);
	int *index = indices.ptrw() + first_index;
	for (int i = 0; i < stripes; i++) {
		*index++ = first + i;
		*index++ = last - i - 1;
		*index++ = first + i + 1;
		*index++ = first + i;
		*index++ = last - i;
		*index++ = last - i - 1;
	}
}

void StyleBoxFlatMesh::draw(RID in_canvas_item, const Rect2 &in_uv_rect) const {
	Vector<Point2> uvs;
	uvs.resize(points.size());
	Point2 *uv = uvs.ptrw();
	for (int i = 0; i < points.size(); i++) {
		uv[i].x = (points[i].x - in_uv_rect.position.x) / in_uv_rect.size.width;
		uv[i].y = (points[i].y - in_uv_rect.position.y) / in_uv_rect.size.height;
	}
	RenderingSystem::get_singleton()->canvas_item_add_triangle_array(in_canvas_item, indices, points, colors, uvs);
}

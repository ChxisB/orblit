/**************************************************************************/
/*  selection_geometry.cpp                                                */

#ifdef DEBUG_ENABLED

#include "selection_geometry.h"

SelectionGeometry::Quad SelectionGeometry::Quad::transformed(const Transform2D &in_xform) const {
	Quad result;
	for (int i = 0; i < 4; i++) {
		result.corners[i] = in_xform.xform(corners[i]);
	}
	return result;
}

SelectionGeometry::Quad SelectionGeometry::rect_quad(const Rect2 &in_rect) {
	const Point2 origin = in_rect.position;
	return { { origin, origin + Point2(in_rect.size.x, 0), origin + in_rect.size, origin + Point2(0, in_rect.size.y) } };
}

SelectionGeometry::ResizeHandles SelectionGeometry::resize_handles(const Quad &in_quad, const Size2 &in_size) {
	ResizeHandles handles;
	for (int i = 0; i < 4; i++) {
		const Point2 corner = in_quad.corners[i];
		const Point2 before = in_quad.corners[(i + 3) % 4];
		const Point2 after = in_quad.corners[(i + 1) % 4];

		// The corner handle sits outside the corner, along the line that halves it.
		Point2 outward = ((corner - before).normalized() + (corner - after).normalized()).normalized();
		outward *= Math::SQRT2 * (in_size.width / 2);
		handles.rects[i * 2] = Rect2((corner + outward - (in_size / 2)).floor(), in_size);

		Point2 middle = (corner + after) / 2;
		middle += (after - corner).orthogonal().normalized() * (in_size.width / 2);
		handles.rects[i * 2 + 1] = Rect2((middle - (in_size / 2)).floor(), in_size);
	}
	return handles;
}

Rect2 SelectionGeometry::anchor_handle(const Point2 &in_anchor, int in_index, bool in_rtl, const Size2 &in_size) {
	const real_t width = in_size.width;
	const real_t height = in_size.height;
	const Rect2 quadrants[4] = {
		Rect2(-width, -height, width, height),
		Rect2(0, -height, -width, height),
		Rect2(0, 0, -width, -height),
		Rect2(-width, 0, width, -height),
	};
	// Right to left layouts swap the two anchors of each horizontal edge.
	const Rect2 &quadrant = quadrants[in_rtl ? in_index ^ 1 : in_index];
	return Rect2(in_anchor + quadrant.position, quadrant.size);
}

Vector2 SelectionGeometry::offset_after_zoom(const Vector2 &in_offset, real_t in_prev_zoom, real_t in_zoom, const Vector2 &in_point) {
	const Vector2 offset = in_offset + (in_point / in_prev_zoom - in_point / in_zoom);

	// Text and thin lines blur unless scene pixels land on screen pixels. That
	// is only possible at whole zoom levels, and snapping at others would jitter.
	const real_t whole_zoom = Math::round(in_zoom);
	if (!Math::is_zero_approx(in_zoom - whole_zoom)) {
		return offset;
	}
	const Vector2 whole = offset.floor();
	return whole + ((offset - whole) * whole_zoom).round() / whole_zoom;
}

Transform3D SelectionGeometry::box_transform(const Transform3D &in_xform, const AABB &in_bounds, real_t in_padding) {
	const Vector3 padding(in_padding, in_padding, in_padding);
	Transform3D box = in_xform;
	box.translate_local(in_bounds.position - padding / 2);
	box.basis = box.basis * Basis::from_scale(in_bounds.size + padding);
	return box;
}

#endif // DEBUG_ENABLED

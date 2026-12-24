/**************************************************************************/
/*  test_selection_geometry.cpp                                           */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_selection_geometry)

#ifdef DEBUG_ENABLED

#include "scene/debugger/selection_geometry.h"

namespace TestSelectionGeometry {

TEST_CASE("[Stage][SelectionGeometry] A rect becomes a clockwise quad") {
	const SelectionGeometry::Quad quad = SelectionGeometry::rect_quad(Rect2(1, 2, 10, 20));
	CHECK(quad.corners[0] == Vector2(1, 2));
	CHECK(quad.corners[1] == Vector2(11, 2));
	CHECK(quad.corners[2] == Vector2(11, 22));
	CHECK(quad.corners[3] == Vector2(1, 22));

	const SelectionGeometry::Quad moved = quad.transformed(Transform2D(0.0f, Vector2(5, 5)));
	CHECK(moved.corners[2] == Vector2(16, 27));
}

TEST_CASE("[Stage][SelectionGeometry] Resize handles alternate corner and edge") {
	// Half pixel offsets keep the floored positions clear of rounding.
	const SelectionGeometry::Quad quad = SelectionGeometry::rect_quad(Rect2(0.5, 0.5, 100, 100));
	const SelectionGeometry::ResizeHandles handles = SelectionGeometry::resize_handles(quad, Size2(10, 10));
	CHECK(handles.rects[0] == Rect2(-10, -10, 10, 10));
	CHECK(handles.rects[1] == Rect2(45, -10, 10, 10));
	CHECK(handles.rects[4] == Rect2(100, 100, 10, 10));
}

TEST_CASE("[Stage][SelectionGeometry] Anchor handles mirror in right to left layouts") {
	const Point2 anchor(100, 50);
	const Size2 size(16, 8);
	CHECK(SelectionGeometry::anchor_handle(anchor, 0, false, size) == Rect2(84, 42, 16, 8));
	CHECK(SelectionGeometry::anchor_handle(anchor, 2, false, size) == Rect2(100, 50, -16, -8));
	CHECK(SelectionGeometry::anchor_handle(anchor, 0, true, size) == SelectionGeometry::anchor_handle(anchor, 1, false, size));
	CHECK(SelectionGeometry::anchor_handle(anchor, 3, true, size) == SelectionGeometry::anchor_handle(anchor, 2, false, size));
}

TEST_CASE("[Stage][SelectionGeometry] Zoom keeps the point under the pointer") {
	const Vector2 point(100, 50);
	const Vector2 loose = SelectionGeometry::offset_after_zoom(Vector2(0.3, 0.3), 1, 1.5, point);
	CHECK(loose.is_equal_approx(Vector2(0.3, 0.3) + point - point / 1.5));

	// A whole zoom level snaps the offset to screen pixels.
	const Vector2 snapped = SelectionGeometry::offset_after_zoom(Vector2(0.3, 0.3), 1, 2, point);
	CHECK(snapped.is_equal_approx(Vector2(50.5, 25.5)));
}

TEST_CASE("[Stage][SelectionGeometry] A box transform covers the padded bounds") {
	const AABB bounds(Vector3(1, 2, 3), Vector3(2, 4, 6));
	const Transform3D box = SelectionGeometry::box_transform(Transform3D(), bounds, 0.5);
	CHECK(box.xform(Vector3()).is_equal_approx(Vector3(0.75, 1.75, 2.75)));
	CHECK(box.xform(Vector3(1, 1, 1)).is_equal_approx(Vector3(3.25, 6.25, 9.25)));
}

} // namespace TestSelectionGeometry

#endif // DEBUG_ENABLED

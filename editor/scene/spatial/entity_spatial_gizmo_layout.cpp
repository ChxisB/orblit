/**************************************************************************/
/*  entity_spatial_gizmo_layout.cpp                                       */

#include "editor/scene/spatial/entity_spatial_gizmo_layout.h"

#include "core/math/math_funcs.h"

namespace EntityGizmoLayout {

namespace {

using EntityTransformRules::Handle;

// The ring of the gizmo that the arc replaces, or -1 for none. The view ring is number 3.
int get_replaced_ring(Handle in_plane) {
	switch (in_plane) {
		case Handle::X_AXIS:
			return 0;
		case Handle::Y_AXIS:
			return 1;
		case Handle::Z_AXIS:
			return 2;
		case Handle::VIEW:
			return 3;
		default:
			return -1;
	}
}

bool is_one_of(Tool in_tool, Tool in_first, Tool in_second) {
	return in_tool == in_first || in_tool == in_second;
}

bool shows_axis(Handle in_plane, Handle in_axis, Handle in_first_plane, Handle in_second_plane) {
	return in_plane == in_axis || in_plane == in_first_plane || in_plane == in_second_plane;
}

} //namespace

real_t get_gizmo_scale(real_t in_gizmo_size, real_t in_pixel_span, real_t in_ui_scale, real_t in_viewport_height) {
	// At low viewport heights the scale follows the height. This keeps the gizmo from growing very large and
	// going outside the viewport.
	const int viewport_base_height = 400 * MAX(1, in_ui_scale);
	return (in_gizmo_size / Math::abs(in_pixel_span)) * MAX(1, in_ui_scale) * MIN(viewport_base_height, in_viewport_height) / viewport_base_height;
}

GizmoParts get_gizmo_parts(const GizmoInput &in_input) {
	const bool arc_keeps_gizmo = in_input.arc_visible && in_input.keep_gizmo_with_arc;
	const bool hide_during_rotation = in_input.arc_visible && !arc_keeps_gizmo;
	const bool hide_during_trackball = in_input.rotating && in_input.trackball;
	const int replaced_ring = arc_keeps_gizmo ? get_replaced_ring(in_input.plane) : -1;

	const bool show_gizmo = in_input.gizmo_visible && !in_input.instant && in_input.transform_gizmo_visible && !in_input.collision_reposition && !hide_during_rotation && !hide_during_trackball;
	const bool show_rotate = show_gizmo && is_one_of(in_input.tool, Tool::TRANSFORM, Tool::ROTATE);

	GizmoParts parts;
	parts.move = show_gizmo && is_one_of(in_input.tool, Tool::TRANSFORM, Tool::MOVE);
	parts.scale = show_gizmo && in_input.tool == Tool::SCALE;
	for (int ring = 0; ring < 3; ring++) {
		parts.rings[ring] = show_rotate && ring != replaced_ring;
	}
	parts.view_ring = show_rotate && replaced_ring != 3;
	parts.shrink_view_ring = replaced_ring >= 0 && replaced_ring < 3;
	parts.trackball = show_rotate;

	// The lines of the axes that an edit is limited to.
	const bool show_axes = in_input.gizmo_visible && in_input.transforming && !hide_during_trackball;
	parts.axes[0] = show_axes && shows_axis(in_input.plane, Handle::X_AXIS, Handle::XY, Handle::XZ);
	parts.axes[1] = show_axes && shows_axis(in_input.plane, Handle::Y_AXIS, Handle::XY, Handle::YZ);
	parts.axes[2] = show_axes && shows_axis(in_input.plane, Handle::Z_AXIS, Handle::XZ, Handle::YZ);
	return parts;
}

} //namespace EntityGizmoLayout

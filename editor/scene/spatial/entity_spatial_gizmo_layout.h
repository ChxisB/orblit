/**************************************************************************/
/*  entity_spatial_gizmo_layout.h                                         */

#pragma once

#include "core/math/math_defs.h"
#include "editor/scene/spatial/entity_spatial_transform_rules.h"

// The size of the transform gizmo of the 3D viewport and the choice of its parts to show. Nothing here reads the scene.
namespace EntityGizmoLayout {

// The scale that keeps the gizmo at about the same size on the screen. The pixel span is how many pixels one unit
// of the world covers at the depth of the gizmo. Short viewports shrink the gizmo so it fits inside.
real_t get_gizmo_scale(real_t in_gizmo_size, real_t in_pixel_span, real_t in_ui_scale, real_t in_viewport_height);

enum class Tool {
	TRANSFORM,
	MOVE,
	ROTATE,
	SCALE,
	OTHER,
};

struct GizmoInput {
	Tool tool = Tool::OTHER;
	bool gizmo_visible = false;
	bool transform_gizmo_visible = false;
	bool instant = false;
	bool collision_reposition = false;
	// The arc that shows the angle of a rotation is on screen. The rings of the gizmo may stay when the settings say so.
	bool arc_visible = false;
	bool keep_gizmo_with_arc = false;
	bool transforming = false;
	bool rotating = false;
	bool trackball = false;
	EntityTransformRules::Handle plane = EntityTransformRules::Handle::VIEW;
};

struct GizmoParts {
	bool move = false;
	bool scale = false;
	bool rings[3] = { false, false, false };
	bool view_ring = false;
	// The view ring keeps its size when the arc takes the place of one of the axis rings.
	bool shrink_view_ring = false;
	bool trackball = false;
	bool axes[3] = { false, false, false };
};

GizmoParts get_gizmo_parts(const GizmoInput &in_input);

} //namespace EntityGizmoLayout

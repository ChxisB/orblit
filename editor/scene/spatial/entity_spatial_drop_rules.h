/**************************************************************************/
/*  entity_spatial_drop_rules.h                                           */

#pragma once

#include "core/math/basis.h"
#include "core/math/transform_spatial.h"

// The math and the choices behind dropping files into the 3D viewport. Nothing here reads the scene.
namespace EntityDropRules {

// A basis whose X axis is the surface normal, and whose Y axis is the world up direction made
// perpendicular to it. An AABB in this basis rests on the surface with one face.
Basis get_surface_basis(const Vector3 &in_normal);

struct AirParams {
	Vector3 ray_origin;
	Vector3 ray_direction;
	bool orthogonal = false;
	Vector3 cursor_position;
	real_t cursor_distance = 0.0;
};

// Where a dropped node goes when the ray hits no surface. It is the point on the ground plane, as long as
// that is within reach, or else a point on a plane that faces the camera at a fixed distance.
Vector3 get_air_position(const AirParams &in_params);

// The transform of a new node, which has its own placement, once it is a child of the parent. A top level
// node ignores the parent and is moved by the drop position.
Transform3D get_child_placement(const Transform3D &in_parent_global, const Transform3D &in_local, const Vector3 &in_drop_position, bool in_top_level);

enum class ParentChoice {
	ROOT,
	SELECTED,
	SELECTED_PARENT,
};

// Alt drops into the root and Shift into the selected node. Otherwise the drop lands next to the selected node.
ParentChoice choose_parent(bool in_alt, bool in_shift, bool in_selected_is_root);

} //namespace EntityDropRules

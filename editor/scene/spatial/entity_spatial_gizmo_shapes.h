/**************************************************************************/
/*  entity_spatial_gizmo_shapes.h                                         */

#pragma once

#include "core/containers/vector.h"
#include "core/math/vector3.h"

// The meshes of the transform gizmo, as plain lists of points. Every shape points along the negative Z axis,
// and the editor turns it to the X, Y or Z axis later. Nothing here touches the renderer.
namespace EntityGizmoShapes {

struct IndexedMesh {
	Vector<Vector3> vertices;
	Vector<Vector3> normals;
	Vector<int> indices;
};

// The cone on a stick that moves a node along an axis. Every three points are one triangle.
Vector<Vector3> move_arrow();

// The arrow with a cube at its end that scales a node along an axis. Every three points are one triangle.
Vector<Vector3> scale_arrow();

// The small square that moves or scales a node in a plane. Every three points are one triangle.
Vector<Vector3> plane_handle();

// The thin ring that rotates a node around an axis.
IndexedMesh rotation_ring();

// The sphere that rotates a node freely.
IndexedMesh trackball_sphere();

} // namespace EntityGizmoShapes

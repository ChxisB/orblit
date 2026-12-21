/**************************************************************************/
/*  entity_spatial_transform_rules.h                                      */

#pragma once

#include "core/math/basis.h"
#include "core/math/plane.h"
#include "core/math/transform_spatial.h"

// The math of moving, rotating and scaling nodes with the gizmo in the 3D viewport. Nothing here reads the scene.
namespace EntityTransformRules {

enum class Kind {
	NONE,
	ROTATE,
	TRANSLATE,
	SCALE,
};

// What the pointer drags: the view plane, an axis, or the plane between two axes. The order matches the
// plane enum of the viewport.
enum class Handle {
	VIEW,
	X_AXIS,
	Y_AXIS,
	Z_AXIS,
	YZ,
	XZ,
	XY,
};

struct TransformRequest {
	Kind kind = Kind::NONE;
	Transform3D original;
	Transform3D original_local;
	// An offset for moving and scaling, and the rotation axis for rotating.
	Vector3 motion;
	// A snap step for moving and scaling, and the angle in radians for rotating.
	double extra = 0;
	bool local = false;
	bool orthogonal = false;
	bool view_axis = false;
	bool snap = false;
	Vector3 center;
};

// The transform that the request leads to, or false for a request without a kind.
bool compute_transform(const TransformRequest &in_request, Transform3D &out_transform);

// The surface that the pointer ray is intersected with while dragging.
struct DragSurface {
	Plane plane;
	// A drag along an axis follows only this direction. It is zero for the view plane, and for plane drags in a move.
	Vector3 axis_mask;
	bool is_plane_drag = false;
};

struct DragContext {
	Basis gizmo_basis;
	Vector3 center;
	Vector3 camera_normal;
};

DragSurface get_drag_surface(Handle in_handle, Kind in_kind, const DragContext &in_context);

// The offset between two points on the surface, for a move. Axis drags are projected onto the axis.
Vector3 get_translate_motion(const DragSurface &in_surface, Handle in_handle, const Vector3 &in_click, const Vector3 &in_point);

// The scale change of a drag, relative to the distance of the click from the center. A click on the center itself cannot scale.
bool get_scale_motion(const DragSurface &in_surface, Handle in_handle, bool in_project_plane, const DragContext &in_context, const Vector3 &in_click, const Vector3 &in_point, Vector3 &out_motion);

// The rotation plane. In perspective it faces the center from the camera, so that the rotation follows the pointer around the center.
Plane get_rotation_plane(const DragContext &in_context, const Vector3 &in_camera_position, bool in_perspective);

struct RotationAxes {
	Vector3 local_axis;
	Vector3 global_axis;
};

// The axis that a rotation turns around, in the node space and in the world.
RotationAxes get_rotation_axes(Handle in_handle, const Vector3 &in_view_axis_local, const DragContext &in_context);

// An angle in radians, rounded to a step in degrees.
double snap_angle(double in_radians, double in_step_degrees);

// The motion for a typed value. A move and a scale use the axes that the handle selects. A rotation uses the axis.
Vector3 get_numeric_axes(Handle in_handle, Kind in_kind, const Vector3 &in_view_axis_local);

} //namespace EntityTransformRules

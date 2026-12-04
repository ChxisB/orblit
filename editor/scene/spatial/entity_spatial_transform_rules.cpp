/**************************************************************************/
/*  entity_spatial_transform_rules.cpp                                    */

#include "entity_spatial_transform_rules.h"

#include "core/math/math_funcs.h"

namespace EntityTransformRules {

namespace {

Vector3 get_axis(const Basis &in_basis, int in_column) {
	return in_basis.get_column(in_column).normalized();
}

// The axis of an axis handle, or the two axes that an XY, XZ or YZ handle spans.
int get_axis_index(Handle in_handle) {
	return static_cast<int>(in_handle) - static_cast<int>(Handle::X_AXIS);
}

// The axis that is not in the handle: YZ is crossed by X, XZ by Y and XY by Z.
int get_plane_normal_index(Handle in_handle) {
	return static_cast<int>(in_handle) - static_cast<int>(Handle::YZ);
}

Transform3D scale_transform(const TransformRequest &in_request) {
	Vector3 motion = in_request.motion;
	if (in_request.snap) {
		motion.snapf(in_request.extra);
	}
	const Vector3 factors = motion + Vector3(1, 1, 1);

	Transform3D scaled;
	if (in_request.local) {
		scaled.basis = in_request.original_local.basis.scaled_local(factors);
		scaled.origin = in_request.original_local.origin;
		return scaled;
	}

	scaled.basis.scale(factors);
	const Transform3D about_center(Basis(), in_request.center);
	scaled = about_center * (scaled * (about_center.inverse() * in_request.original));
	// The orthogonal scale leaves the origin where the scale about the center put it.
	if (in_request.orthogonal) {
		scaled.basis = in_request.original.basis.scaled_orthogonal(factors);
	}
	return scaled;
}

Transform3D translate_transform(const TransformRequest &in_request) {
	Vector3 motion = in_request.motion;
	if (in_request.snap) {
		motion.snapf(in_request.extra);
	}
	return in_request.local ? in_request.original_local.translated_local(motion) : in_request.original.translated(motion);
}

Transform3D rotate_transform(const TransformRequest &in_request) {
	const Basis parent_basis = in_request.original.basis * in_request.original_local.basis.inverse();
	const bool about_node_axis = in_request.local && !in_request.view_axis;
	const Vector3 axis = about_node_axis ? in_request.original_local.basis.xform(in_request.motion) : parent_basis.xform_inv(in_request.motion);
	const Basis turn(axis.normalized(), in_request.extra);

	Transform3D rotated;
	if (in_request.local) {
		rotated.basis = turn * in_request.original_local.basis;
		rotated.origin = in_request.original_local.origin;
	} else {
		rotated.basis = parent_basis * turn * in_request.original_local.basis;
		rotated.origin = Basis(in_request.motion, in_request.extra).xform(in_request.original.origin - in_request.center) + in_request.center;
	}
	return rotated;
}

// The plane that contains the center and is as square to the pointer as an axis drag allows.
Plane get_axis_drag_plane(const Vector3 &in_axis, const DragContext &in_context) {
	return Plane(in_axis.cross(in_axis.cross(in_context.camera_normal)).normalized(), in_context.center);
}

} //namespace

bool compute_transform(const TransformRequest &in_request, Transform3D &out_transform) {
	switch (in_request.kind) {
		case Kind::SCALE:
			out_transform = scale_transform(in_request);
			return true;
		case Kind::TRANSLATE:
			out_transform = translate_transform(in_request);
			return true;
		case Kind::ROTATE:
			out_transform = rotate_transform(in_request);
			return true;
		case Kind::NONE:
			break;
	}
	return false;
}

DragSurface get_drag_surface(Handle in_handle, Kind in_kind, const DragContext &in_context) {
	DragSurface surface;
	if (in_handle == Handle::VIEW) {
		surface.plane = Plane(in_context.camera_normal, in_context.center);
		return surface;
	}

	if (in_handle == Handle::X_AXIS || in_handle == Handle::Y_AXIS || in_handle == Handle::Z_AXIS) {
		surface.axis_mask = get_axis(in_context.gizmo_basis, get_axis_index(in_handle));
		surface.plane = get_axis_drag_plane(surface.axis_mask, in_context);
		return surface;
	}

	const int normal_index = get_plane_normal_index(in_handle);
	surface.plane = Plane(get_axis(in_context.gizmo_basis, normal_index), in_context.center);
	surface.is_plane_drag = true;
	// Scaling in a plane can be limited to the diagonal of the plane, and so it keeps the sum of the two axes.
	if (in_kind == Kind::SCALE) {
		surface.axis_mask = get_axis(in_context.gizmo_basis, (normal_index + 1) % 3) + get_axis(in_context.gizmo_basis, (normal_index + 2) % 3);
	}
	return surface;
}

Vector3 get_translate_motion(const DragSurface &in_surface, Handle in_handle, const Vector3 &in_click, const Vector3 &in_point) {
	const Vector3 motion = in_point - in_click;
	if (in_handle == Handle::VIEW || in_surface.is_plane_drag) {
		return motion;
	}
	return in_surface.axis_mask.dot(motion) * in_surface.axis_mask;
}

bool get_scale_motion(const DragSurface &in_surface, Handle in_handle, bool in_project_plane, const DragContext &in_context, const Vector3 &in_click, const Vector3 &in_point, Vector3 &out_motion) {
	Vector3 motion = in_point - in_click;
	if (in_handle != Handle::VIEW) {
		if (!in_surface.is_plane_drag || in_project_plane) {
			motion = in_surface.axis_mask.dot(motion) * in_surface.axis_mask;
		}
	} else {
		const real_t click_distance = in_click.distance_to(in_context.center);
		if (click_distance == 0) {
			return false;
		}
		const real_t change = in_point.distance_to(in_context.center) - click_distance;
		motion = Vector3(change, change, change);
	}

	out_motion = motion / in_click.distance_to(in_context.center);
	return true;
}

Plane get_rotation_plane(const DragContext &in_context, const Vector3 &in_camera_position, bool in_perspective) {
	if (in_perspective) {
		const Vector3 to_center = in_context.center - in_camera_position;
		if (!to_center.is_zero_approx()) {
			return Plane(to_center.normalized(), in_context.center);
		}
	}
	return Plane(in_context.camera_normal, in_context.center);
}

RotationAxes get_rotation_axes(Handle in_handle, const Vector3 &in_view_axis_local, const DragContext &in_context) {
	RotationAxes axes;
	if (in_handle == Handle::VIEW) {
		axes.local_axis = in_view_axis_local;
		axes.global_axis = in_context.camera_normal;
		return axes;
	}

	if (in_handle == Handle::X_AXIS || in_handle == Handle::Y_AXIS || in_handle == Handle::Z_AXIS) {
		axes.local_axis[get_axis_index(in_handle)] = 1;
	}
	axes.global_axis = in_context.gizmo_basis.xform(axes.local_axis).normalized();
	return axes;
}

double snap_angle(double in_radians, double in_step_degrees) {
	return Math::deg_to_rad(Math::snapped(Math::rad_to_deg(in_radians), in_step_degrees));
}

Vector3 get_numeric_axes(Handle in_handle, Kind in_kind, const Vector3 &in_view_axis_local) {
	switch (in_handle) {
		case Handle::VIEW:
			if (in_kind == Kind::ROTATE) {
				return in_view_axis_local;
			}
			return in_kind == Kind::SCALE ? Vector3(1, 1, 1) : Vector3(1, 0, 0);
		case Handle::X_AXIS:
			return Vector3(1, 0, 0);
		case Handle::Y_AXIS:
			return Vector3(0, 1, 0);
		case Handle::Z_AXIS:
			return Vector3(0, 0, 1);
		case Handle::XY:
			return Vector3(1, 1, 0);
		case Handle::XZ:
			return Vector3(1, 0, 1);
		case Handle::YZ:
			return Vector3(0, 1, 1);
	}
	return Vector3();
}

} //namespace EntityTransformRules

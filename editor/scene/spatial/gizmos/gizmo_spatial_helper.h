/**************************************************************************/
/*  gizmo_spatial_helper.h                                                     */

#pragma once

#include "core/object/ref_counted.h"

class Camera3D;

class Gizmo3DHelper : public RefCounted {
	ORBLIT_CLASS(Gizmo3DHelper, RefCounted);

	Variant initial_value;
	Transform3D initial_transform;

private:
	void _cylinder_or_capsule_or_cone_frustum_set_handle(const Vector3 in_segment[2], int in_id_arg, real_t &out_height_arg, real_t &out_radius_top, real_t &out_radius_bottom, Vector3 &out_position, bool in_is_capsule, bool in_is_frustum);
	String _cylinder_or_capsule_or_cone_frustum_get_handle_name(int in_id_arg) const;

public:
	/**
	 * Initializes a new action involving a handle.
	 *
	 * Depending on the type of gizmo that will be used, different formats for the `in_initial_value` are required:
	 * Box: The size of the box as `Vector3`
	 * Cylinder or Capsule: A `Vector2` of the form `Vector2(radius, height)`
	 * Cone frustum: A `Vector3` of the form `Vector3(radius_top, radius_bottom, height)`
	 */
	void initialize_handle_action(const Variant &in_initial_value, const Transform3D &in_initial_transform);
	void get_segment(Camera3D *in_camera, const Point2 &in_point, Vector3 *out_segment);

	// Box

	Vector<Vector3> box_get_handles(const Vector3 &in_box_size);
	String box_get_handle_name(int in_id_arg) const;
	void box_set_handle(const Vector3 in_segment[2], int in_id_arg, Vector3 &out_box_size, Vector3 &out_box_position);
	void box_commit_handle(const String &in_action_name, bool in_cancel, Object *in_position_object, Object *in_size_object = nullptr, const StringName &in_position_property = "global_position", const StringName &in_size_property = "size");

	// Cylinder

	Vector<Vector3> cylinder_get_handles(real_t in_height_arg, real_t in_radius);
	_FORCE_INLINE_ String cylinder_get_handle_name(int in_id_arg) { return _cylinder_or_capsule_or_cone_frustum_get_handle_name(in_id_arg); }
	_FORCE_INLINE_ void cylinder_set_handle(const Vector3 in_segment[2], int in_id_arg, real_t &out_height_arg, real_t &out_radius, Vector3 &out_cylinder_position) {
		real_t radius_bottom;
		_cylinder_or_capsule_or_cone_frustum_set_handle(in_segment, in_id_arg, out_height_arg, out_radius, radius_bottom, out_cylinder_position, false, false);
	}
	void cylinder_commit_handle(int in_id_arg, const String &in_radius_action_name, const String &in_height_action_name, bool in_cancel, Object *in_position_object, Object *in_height_object = nullptr, Object *in_radius_object = nullptr, const StringName &in_position_property = "global_position", const StringName &in_height_property = "height", const StringName &in_radius_property = "radius");

	// Capsule

	_FORCE_INLINE_ Vector<Vector3> capsule_get_handles(real_t in_height_arg, real_t in_radius) { return cylinder_get_handles(in_height_arg, in_radius); }
	_FORCE_INLINE_ String capsule_get_handle_name(int in_id_arg) { return _cylinder_or_capsule_or_cone_frustum_get_handle_name(in_id_arg); }
	_FORCE_INLINE_ void capsule_set_handle(const Vector3 in_segment[2], int in_id_arg, real_t &out_height_arg, real_t &out_radius, Vector3 &out_capsule_position) {
		real_t radius_bottom;
		_cylinder_or_capsule_or_cone_frustum_set_handle(in_segment, in_id_arg, out_height_arg, out_radius, radius_bottom, out_capsule_position, true, false);
	}
	_FORCE_INLINE_ void capsule_commit_handle(int in_id_arg, const String &in_radius_action_name, const String &in_height_action_name, bool in_cancel, Object *in_position_object, Object *in_height_object = nullptr, Object *in_radius_object = nullptr, const StringName &in_position_property = "global_position", const StringName &in_height_property = "height", const StringName &in_radius_property = "radius") {
		cylinder_commit_handle(in_id_arg, in_radius_action_name, in_height_action_name, in_cancel, in_position_object, in_height_object, in_radius_object, in_position_property, in_height_property, in_radius_property);
	}

	// Cone frustum

	Vector<Vector3> cone_frustum_get_handles(real_t in_height_arg, real_t in_radius_top, real_t in_radius_bottom);
	_FORCE_INLINE_ String cone_frustum_get_handle_name(int in_id_arg) { return _cylinder_or_capsule_or_cone_frustum_get_handle_name(in_id_arg); }
	_FORCE_INLINE_ void cone_frustum_set_handle(const Vector3 in_segment[2], int in_id_arg, real_t &out_height_arg, real_t &out_radius_top, real_t &out_radius_bottom, Vector3 &out_frustum_position) {
		_cylinder_or_capsule_or_cone_frustum_set_handle(in_segment, in_id_arg, out_height_arg, out_radius_top, out_radius_bottom, out_frustum_position, false, true);
	}
	void cone_frustum_commit_handle(int in_id_arg, const String &in_radius_action_name, const String &in_height_action_name, bool in_cancel, Object *in_position_object, Object *in_height_object = nullptr, Object *in_radius_top_object = nullptr, Object *in_radius_bottom_object = nullptr, const StringName &in_position_property = "global_position", const StringName &in_height_property = "height", const StringName &in_radius_top_property = "top_radius", const StringName &in_radius_bottom_property = "bottom_radius");
};

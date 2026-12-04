/**************************************************************************/
/*  gizmo_spatial_helper.cpp                                                   */

#include "gizmo_spatial_helper.h"

#include "core/input/input.h"
#include "core/math/geometry_spatial.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "scene/spatial/camera_spatial.h"

void Gizmo3DHelper::initialize_handle_action(const Variant &in_initial_value, const Transform3D &in_initial_transform) {
	initial_value = in_initial_value;
	initial_transform = in_initial_transform;
}

void Gizmo3DHelper::get_segment(Camera3D *in_camera, const Point2 &in_point, Vector3 *out_segment) {
	Transform3D gt = initial_transform;
	Transform3D gi = gt.affine_inverse();

	Vector3 ray_from = in_camera->project_ray_origin(in_point);
	Vector3 ray_dir = in_camera->project_ray_normal(in_point);

	out_segment[0] = gi.xform(ray_from);
	out_segment[1] = gi.xform(ray_from + ray_dir * 4096);
}

Vector<Vector3> Gizmo3DHelper::box_get_handles(const Vector3 &in_box_size) {
	Vector<Vector3> handles;
	for (int i = 0; i < 3; i++) {
		Vector3 ax;
		ax[i] = in_box_size[i] / 2;
		handles.push_back(ax);
		handles.push_back(-ax);
	}
	return handles;
}

String Gizmo3DHelper::box_get_handle_name(int in_id_arg) const {
	switch (in_id_arg) {
		case 0:
		case 1:
			return "Size X";
		case 2:
		case 3:
			return "Size Y";
		case 4:
		case 5:
			return "Size Z";
	}
	return "";
}

void Gizmo3DHelper::box_set_handle(const Vector3 in_segment[2], int in_id_arg, Vector3 &out_box_size, Vector3 &out_box_position) {
	int axis = in_id_arg / 2;
	int sign = in_id_arg % 2 * -2 + 1;

	Vector3 initial_size = initial_value;
	float neg_end = initial_size[axis] * -0.5;
	float pos_end = initial_size[axis] * 0.5;

	Vector3 axis_segment[2] = { Vector3(), Vector3() };
	axis_segment[0][axis] = 4096.0;
	axis_segment[1][axis] = -4096.0;
	Vector3 ra, rb;
	Geometry3D::get_closest_points_between_segments(axis_segment[0], axis_segment[1], in_segment[0], in_segment[1], ra, rb);

	// Calculate new size.
	out_box_size = initial_size;
	if (Input::get_singleton()->is_key_pressed(Key::ALT)) {
		out_box_size[axis] = ra[axis] * sign * 2;
	} else {
		out_box_size[axis] = sign > 0 ? ra[axis] - neg_end : pos_end - ra[axis];
	}

	// Snap to grid.
	if (Entity3DEditor::get_singleton()->is_snap_enabled()) {
		out_box_size[axis] = Math::snapped(out_box_size[axis], Entity3DEditor::get_singleton()->get_translate_snap());
	}
	out_box_size[axis] = MAX(out_box_size[axis], 0.001);

	// Adjust position.
	if (Input::get_singleton()->is_key_pressed(Key::ALT)) {
		out_box_position = initial_transform.get_origin();
	} else {
		if (sign > 0) {
			pos_end = neg_end + out_box_size[axis];
		} else {
			neg_end = pos_end - out_box_size[axis];
		}

		Vector3 offset;
		offset[axis] = (pos_end + neg_end) * 0.5;
		out_box_position = initial_transform.xform(offset);
	}
}

void Gizmo3DHelper::box_commit_handle(const String &in_action_name, bool in_cancel, Object *in_position_object, Object *in_size_object, const StringName &in_position_property, const StringName &in_size_property) {
	if (!in_size_object) {
		in_size_object = in_position_object;
	}

	if (in_cancel) {
		in_size_object->set(in_size_property, initial_value);
		in_position_object->set(in_position_property, initial_transform.get_origin());
		return;
	}

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(in_action_name);
	ur->add_do_property(in_size_object, in_size_property, in_size_object->get(in_size_property));
	ur->add_do_property(in_position_object, in_position_property, in_position_object->get(in_position_property));
	ur->add_undo_property(in_size_object, in_size_property, initial_value);
	ur->add_undo_property(in_position_object, in_position_property, initial_transform.get_origin());
	ur->commit_action();
}

Vector<Vector3> Gizmo3DHelper::cylinder_get_handles(real_t in_height_arg, real_t in_radius) {
	Vector<Vector3> handles;
	handles.push_back(Vector3(0, in_height_arg * 0.5, 0));
	handles.push_back(Vector3(0, in_height_arg * -0.5, 0));
	handles.push_back(Vector3(in_radius, 0, 0));
	return handles;
}

String Gizmo3DHelper::_cylinder_or_capsule_or_cone_frustum_get_handle_name(int in_id_arg) const {
	if (in_id_arg < 2) {
		return "Height";
	} else {
		return "Radius";
	}
}

void Gizmo3DHelper::_cylinder_or_capsule_or_cone_frustum_set_handle(const Vector3 in_segment[2], int in_id_arg, real_t &out_height_arg, real_t &out_radius_top, real_t &out_radius_bottom, Vector3 &out_position, bool in_is_capsule, bool in_is_frustum) {
	RETURN_IF(in_is_capsule && in_is_frustum);

	real_t initial_radius_top, initial_radius_bottom, initial_height;
	if (in_is_frustum) {
		initial_radius_top = initial_value.operator Vector3().x;
		initial_radius_bottom = initial_value.operator Vector3().y;
		initial_height = initial_value.operator Vector3().z;
	} else {
		initial_radius_top = initial_value.operator Vector2().x;
		initial_radius_bottom = initial_radius_top;
		initial_height = initial_value.operator Vector2().y;
	}

	int sign = in_id_arg == 1 ? -1 : 1;
	int axis = in_id_arg >= 2 ? 0 : 1;

	Vector3 axis_vector;
	axis_vector[axis] = sign;
	Vector3 ra, rb;
	Geometry3D::get_closest_points_between_segments(axis_vector * -4096, axis_vector * 4096, in_segment[0], in_segment[1], ra, rb);
	float d = axis_vector.dot(ra);

	// Snap to grid.
	if (Entity3DEditor::get_singleton()->is_snap_enabled()) {
		d = Math::snapped(d, Entity3DEditor::get_singleton()->get_translate_snap());
	}

	if (in_id_arg < 2) {
		// Adjust height.
		if (Input::get_singleton()->is_key_pressed(Key::ALT)) {
			out_height_arg = d * 2.0;
		} else {
			out_height_arg = (initial_height * 0.5) + d;
		}

		if (out_height_arg < 0.001) {
			out_height_arg = 0.001;
		}

		// Adjust position.
		if (Input::get_singleton()->is_key_pressed(Key::ALT)) {
			out_position = initial_transform.get_origin();
		} else {
			Vector3 offset;
			offset[axis] = (out_height_arg - initial_height) * 0.5 * sign;
			out_position = initial_transform.xform(offset);
		}

		if (in_is_capsule) {
			out_radius_top = MIN(initial_radius_top, out_height_arg / 2.0);
			out_radius_bottom = out_radius_top;
		} else {
			out_radius_top = initial_radius_top;
			out_radius_bottom = initial_radius_bottom;
		}
	} else {
		// Adjust radius.
		if (d < 0.001) {
			d = 0.001;
		}
		if (!in_is_frustum) {
			out_radius_top = d;
			out_radius_bottom = d;
		} else {
			real_t diff = d - (initial_radius_bottom + initial_radius_top) / 2.0;
			diff = MAX(MAX(-initial_radius_bottom + 0.001, -initial_radius_top + 0.001), diff);
			out_radius_top = initial_radius_top + diff;
			out_radius_bottom = initial_radius_bottom + diff;
		}

		out_position = initial_transform.get_origin();

		if (in_is_capsule) {
			out_height_arg = MAX(initial_height, out_radius_top * 2.0);
		} else {
			out_height_arg = initial_height;
		}
	}
}

void Gizmo3DHelper::cylinder_commit_handle(int in_id_arg, const String &in_radius_action_name, const String &in_height_action_name, bool in_cancel, Object *in_position_object, Object *in_height_object, Object *in_radius_object, const StringName &in_position_property, const StringName &in_height_property, const StringName &in_radius_property) {
	if (!in_height_object) {
		in_height_object = in_position_object;
	}
	if (!in_radius_object) {
		in_radius_object = in_position_object;
	}

	if (in_cancel) {
		in_radius_object->set(in_radius_property, initial_value.operator Vector2().x);
		in_height_object->set(in_height_property, initial_value.operator Vector2().y);
		in_position_object->set(in_position_property, initial_transform.get_origin());
		return;
	}

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(in_id_arg < 2 ? in_height_action_name : in_radius_action_name);
	ur->add_do_property(in_radius_object, in_radius_property, in_radius_object->get(in_radius_property));
	ur->add_undo_property(in_radius_object, in_radius_property, initial_value.operator Vector2().x);
	ur->add_do_property(in_height_object, in_height_property, in_height_object->get(in_height_property));
	ur->add_undo_property(in_height_object, in_height_property, initial_value.operator Vector2().y);
	ur->add_do_property(in_position_object, in_position_property, in_position_object->get(in_position_property));
	ur->add_undo_property(in_position_object, in_position_property, initial_transform.get_origin());
	ur->commit_action();
}

Vector<Vector3> Gizmo3DHelper::cone_frustum_get_handles(real_t in_height_arg, real_t in_radius_top, real_t in_radius_bottom) {
	Vector<Vector3> handles;
	handles.push_back(Vector3(0, in_height_arg * 0.5, 0));
	handles.push_back(Vector3(0, in_height_arg * -0.5, 0));
	handles.push_back(Vector3((in_radius_top + in_radius_bottom) / 2.0, 0, 0));
	return handles;
}

void Gizmo3DHelper::cone_frustum_commit_handle(int in_id_arg, const String &in_radius_action_name, const String &in_height_action_name, bool in_cancel, Object *in_position_object, Object *in_height_object, Object *in_radius_top_object, Object *in_radius_bottom_object, const StringName &in_position_property, const StringName &in_height_property, const StringName &in_radius_top_property, const StringName &in_radius_bottom_property) {
	if (!in_height_object) {
		in_height_object = in_position_object;
	}
	if (!in_radius_top_object) {
		in_radius_top_object = in_position_object;
	}
	if (!in_radius_bottom_object) {
		in_radius_bottom_object = in_position_object;
	}

	if (in_cancel) {
		in_radius_top_object->set(in_radius_top_property, initial_value.operator Vector3().x);
		in_radius_bottom_object->set(in_radius_bottom_property, initial_value.operator Vector3().y);
		in_height_object->set(in_height_property, initial_value.operator Vector3().z);
		in_position_object->set(in_position_property, initial_transform.get_origin());
		return;
	}

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(in_id_arg < 2 ? in_height_action_name : in_radius_action_name);
	ur->add_do_property(in_radius_top_object, in_radius_top_property, in_radius_top_object->get(in_radius_top_property));
	ur->add_do_property(in_radius_bottom_object, in_radius_bottom_property, in_radius_bottom_object->get(in_radius_bottom_property));
	ur->add_undo_property(in_radius_top_object, in_radius_top_property, initial_value.operator Vector3().x);
	ur->add_undo_property(in_radius_bottom_object, in_radius_bottom_property, initial_value.operator Vector3().y);
	ur->add_do_property(in_height_object, in_height_property, in_height_object->get(in_height_property));
	ur->add_undo_property(in_height_object, in_height_property, initial_value.operator Vector3().z);
	ur->add_do_property(in_position_object, in_position_property, in_position_object->get(in_position_property));
	ur->add_undo_property(in_position_object, in_position_property, initial_transform.get_origin());
	ur->commit_action();
}

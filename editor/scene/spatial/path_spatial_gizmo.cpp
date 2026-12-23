/**************************************************************************/
/*  path_spatial_gizmo.cpp                                                */

#include "core/object/callable_mp.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/path_spatial_editor_plugin.h"
#include "editor/scene/spatial/path_spatial_rules.h"
#include "scene/resources/curve.h"
#include "scene/ui/button.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "systems/physics_spatial/direct_states/physics_direct_space_state_spatial.h"
#endif // PHYSICS_SPATIAL_DISABLED

static Vector3 path_spatial_snapped(const Vector3 &p_position) {
	const Entity3DEditor *editor = Entity3DEditor::get_singleton();
	return editor->is_snap_enabled() ? p_position.snappedf(editor->get_translate_snap()) : p_position;
}

static void path_spatial_set_control(const Ref<Curve3D> &p_curve, int p_index, bool p_is_in, const Vector3 &p_offset) {
	if (p_is_in) {
		p_curve->set_point_in(p_index, p_offset);
	} else {
		p_curve->set_point_out(p_index, p_offset);
	}
}

Path3DGizmo::Path3DGizmo(Path3D *p_path) {
	path = p_path;
	set_entity_3d(p_path);

	// One connection covers every edit, so no edit has to ask for the update.
	path->connect("curve_changed", member_callable(this, &Path3DGizmo::_update_transform_gizmo));
	path->connect("debug_color_changed", member_callable(this, &Path3DGizmo::redraw));

	// Each tool shows its own set of handles.
	const Path3DEditorPlugin *plugin = Path3DEditorPlugin::singleton;
	Button *const *modes = plugin->mode_buttons;
	for (Button *tool : { modes[Path3DEditorPlugin::MODE_EDIT], modes[Path3DEditorPlugin::MODE_EDIT_CURVE], modes[Path3DEditorPlugin::MODE_CREATE], modes[Path3DEditorPlugin::MODE_DELETE], plugin->curve_closed }) {
		tool->connect(SCENE_NAME(pressed), member_callable(this, &Path3DGizmo::redraw));
	}
}

void Path3DGizmo::_update_transform_gizmo() {
	Entity3DEditor::get_singleton()->update_transform_gizmo();
}

String Path3DGizmo::get_handle_name(int p_id, bool p_secondary) const {
	if (path->get_curve().is_null()) {
		return "";
	}
	if (!p_secondary) {
		return TTR("Curve Point #") + itos(p_id);
	}

	const HandleInfo info = _secondary_handles_info[p_id];
	switch (info.type) {
		case HANDLE_TYPE_IN:
			return TTR("Handle In #") + itos(info.point_idx);
		case HANDLE_TYPE_OUT:
			return TTR("Handle Out #") + itos(info.point_idx);
		case HANDLE_TYPE_TILT:
			return TTR("Handle Tilt #") + itos(info.point_idx);
	}
	return "";
}

// Also notes where the handle is, for the plane the drag moves in.
Variant Path3DGizmo::get_handle_value(int p_id, bool p_secondary) const {
	const Ref<Curve3D> curve = path->get_curve();
	if (curve.is_null()) {
		return Variant();
	}
	if (!p_secondary) {
		original = curve->get_point_position(p_id);
		return original;
	}

	const HandleInfo info = _secondary_handles_info[p_id];
	if (info.type == HANDLE_TYPE_TILT) {
		return curve->get_point_tilt(info.point_idx);
	}
	const Vector3 offset = info.type == HANDLE_TYPE_IN ? curve->get_point_in(info.point_idx) : curve->get_point_out(info.point_idx);
	original = offset + curve->get_point_position(info.point_idx);
	return offset;
}

// A drag of one control handle can move the other. Both are kept here, so both
// can be put back.
void Path3DGizmo::begin_handle_action(int p_id, bool p_secondary) {
	EditorEntity3DGizmo::begin_handle_action(p_id, p_secondary);
	const Ref<Curve3D> curve = path->get_curve();
	if (!p_secondary || curve.is_null()) {
		return;
	}
	const HandleInfo info = _secondary_handles_info[p_id];
	if (info.type != HANDLE_TYPE_TILT) {
		start_in = curve->get_point_in(info.point_idx);
		start_out = curve->get_point_out(info.point_idx);
	}
}

// The plane through the handle that faces the camera.
Plane Path3DGizmo::_drag_plane(const Camera3D *p_camera) const {
	return Plane(p_camera->get_transform().basis.get_column(2), path->get_global_transform().xform(original));
}

void Path3DGizmo::set_handle(int p_id, bool p_secondary, Camera3D *p_camera, const Point2 &p_point) {
	const Ref<Curve3D> curve = path->get_curve();
	if (curve.is_null()) {
		return;
	}
	// A primary handle id is the index of its point.
	if (!p_secondary) {
		_drag_point(curve, p_id, p_camera, p_point);
		return;
	}
	const HandleInfo info = _secondary_handles_info[p_id];
	if (info.type == HANDLE_TYPE_TILT) {
		_drag_tilt(curve, info.point_idx, p_camera, p_point);
	} else {
		_drag_control(curve, info, p_camera, p_point);
	}
}

void Path3DGizmo::_drag_point(const Ref<Curve3D> &p_curve, int p_index, Camera3D *p_camera, const Point2 &p_mouse) {
	Path3DEditorPlugin *plugin = Path3DEditorPlugin::singleton;
	// The physics space can only be read in a physics frame, so the drag is
	// kept and applied from there.
	if (!plugin->pending_drag.waiting || !plugin->in_physics_frame) {
		plugin->pending_drag = { true, p_index, p_mouse, p_camera };
		return;
	}

	const Transform3D to_local = path->get_global_transform().affine_inverse();
	const Vector3 ray_from = p_camera->project_ray_origin(p_mouse);
	const Vector3 ray_dir = p_camera->project_ray_normal(p_mouse);
	if (plugin->snap_to_collider) {
		PS3DT::RayParameters ray;
		ray.from = ray_from;
		ray.to = ray_from + ray_dir * p_camera->get_far();
		PS3DT::RayResult result;
		if (p_camera->get_world_3d()->get_direct_space_state()->intersect_ray(ray, result)) {
			p_curve->set_point_position(p_index, to_local.xform(result.position));
			return;
		}
	}
	Vector3 hit;
	if (_drag_plane(p_camera).intersects_ray(ray_from, ray_dir, &hit)) {
		p_curve->set_point_position(p_index, to_local.xform(path_spatial_snapped(hit)));
	}
}

// Two handles on the same spot are told apart by the direction of the first
// movement after the overlap is seen.
void Path3DGizmo::_resolve_overlap(const Ref<Curve3D> &p_curve, const HandleInfo &p_info, const Vector3 &p_offset) {
	const int index = p_info.point_idx;
	if (control_points_overlapped) {
		control_points_overlapped = false;
		const Vector3 delta = p_offset - (p_info.type == HANDLE_TYPE_IN ? p_curve->get_point_in(index) : p_curve->get_point_out(index));
		const Vector3 here = p_curve->get_point_position(index);
		const bool takes_in = path_spatial_rules::leans_toward(delta, p_curve->get_point_position(index - 1) - here, p_curve->get_point_position(index + 1) - here);
		if (takes_in != (p_info.type == HANDLE_TYPE_IN)) {
			swapped_control_points_idx = index;
		}
	}
	const bool inner = index > 0 && index < p_curve->get_point_count() - 1;
	if (inner && p_curve->get_point_in(index).is_equal_approx(p_curve->get_point_out(index))) {
		control_points_overlapped = true;
	}
}

void Path3DGizmo::_drag_control(const Ref<Curve3D> &p_curve, const HandleInfo &p_info, Camera3D *p_camera, const Point2 &p_mouse) {
	Vector3 hit;
	if (!_drag_plane(p_camera).intersects_ray(p_camera->project_ray_origin(p_mouse), p_camera->project_ray_normal(p_mouse), &hit)) {
		return;
	}
	const Path3DEditorPlugin *plugin = Path3DEditorPlugin::singleton;
	const int index = p_info.point_idx;
	const Vector3 local = path->get_global_transform().affine_inverse().xform(hit) - p_curve->get_point_position(index);
	const Vector3 offset = path_spatial_snapped(local);
	_resolve_overlap(p_curve, p_info, offset);

	const bool takes_in = (p_info.type == HANDLE_TYPE_IN) != (swapped_control_points_idx == index);
	path_spatial_set_control(p_curve, index, takes_in, offset);
	if (!plugin->mirror_angle_enabled()) {
		return;
	}
	const float own_length = (takes_in ? start_out : start_in).length();
	path_spatial_set_control(p_curve, index, !takes_in, path_spatial_rules::mirrored_handle(offset, plugin->mirror_length_enabled(), own_length));
}

void Path3DGizmo::_drag_tilt(const Ref<Curve3D> &p_curve, int p_index, Camera3D *p_camera, const Point2 &p_mouse) {
	const Transform3D to_global = path->get_global_transform();
	const Vector3 position = p_curve->get_point_position(p_index);
	const Basis posture = p_curve->get_point_baked_posture(p_index);
	const Vector3 tangent = -posture.get_column(2);
	const Plane across = to_global.xform(Plane(tangent, position));

	Vector3 hit;
	if (!across.intersects_ray(p_camera->project_ray_origin(p_mouse), p_camera->project_ray_normal(p_mouse), &hit)) {
		return;
	}
	const Vector3 direction = to_global.affine_inverse().xform(hit) - position;
	real_t tilt = posture.get_column(1).signed_angle_to(direction, tangent);
	const Entity3DEditor *editor = Entity3DEditor::get_singleton();
	if (editor->is_snap_enabled()) {
		tilt = Math::deg_to_rad(Math::snapped(Math::rad_to_deg(tilt), editor->get_rotate_snap()));
	}
	p_curve->set_point_tilt(p_index, tilt);
}

void Path3DGizmo::commit_handle(int p_id, bool p_secondary, const Variant &p_restore, bool p_cancel) {
	swapped_control_points_idx = -1;
	control_points_overlapped = false;

	const Ref<Curve3D> curve = path->get_curve();
	if (curve.is_null() || !Path3DEditorPlugin::singleton) {
		return;
	}
	if (!p_secondary && !Path3DEditorPlugin::singleton->_is_mode(Path3DEditorPlugin::MODE_EDIT)) {
		_commit_position(curve, p_id, p_restore, p_cancel);
		return;
	}
	const HandleInfo info = _secondary_handles_info[p_id];
	if (info.type == HANDLE_TYPE_TILT) {
		_commit_tilt(curve, info.point_idx, p_restore, p_cancel);
	} else {
		_commit_control(curve, info, p_restore, p_cancel);
	}
}

void Path3DGizmo::_commit_position(const Ref<Curve3D> &p_curve, int p_index, const Variant &p_restore, bool p_cancel) {
	if (p_cancel) {
		p_curve->set_point_position(p_index, p_restore);
		return;
	}
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Set Curve Point Position"));
	undo_redo->add_do_method(p_curve.ptr(), "set_point_position", p_index, p_curve->get_point_position(p_index));
	undo_redo->add_undo_method(p_curve.ptr(), "set_point_position", p_index, p_restore);
	undo_redo->commit_action();
}

void Path3DGizmo::_commit_tilt(const Ref<Curve3D> &p_curve, int p_index, const Variant &p_restore, bool p_cancel) {
	if (p_cancel) {
		p_curve->set_point_tilt(p_index, p_restore);
		return;
	}
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Set Curve Point Tilt"));
	undo_redo->add_do_method(p_curve.ptr(), "set_point_tilt", p_index, p_curve->get_point_tilt(p_index));
	undo_redo->add_undo_method(p_curve.ptr(), "set_point_tilt", p_index, p_restore);
	undo_redo->commit_action();
}

// A drag can move the other handle of the point too, by mirroring or by the two
// trading places. That one goes back to where it started as well.
void Path3DGizmo::_commit_control(const Ref<Curve3D> &p_curve, const HandleInfo &p_info, const Variant &p_restore, bool p_cancel) {
	const int index = p_info.point_idx;
	const bool is_in = p_info.type == HANDLE_TYPE_IN;
	const Vector3 other_start = is_in ? start_out : start_in;
	if (p_cancel) {
		path_spatial_set_control(p_curve, index, is_in, p_restore);
		path_spatial_set_control(p_curve, index, !is_in, other_start);
		return;
	}

	const Vector3 own = is_in ? p_curve->get_point_in(index) : p_curve->get_point_out(index);
	const Vector3 other = is_in ? p_curve->get_point_out(index) : p_curve->get_point_in(index);
	const StringName own_setter = is_in ? "set_point_in" : "set_point_out";
	const StringName other_setter = is_in ? "set_point_out" : "set_point_in";
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(is_in ? TTR("Set Curve In Position") : TTR("Set Curve Out Position"));
	undo_redo->add_do_method(p_curve.ptr(), own_setter, index, own);
	undo_redo->add_undo_method(p_curve.ptr(), own_setter, index, p_restore);
	if (other != other_start) {
		undo_redo->add_do_method(p_curve.ptr(), other_setter, index, other);
		undo_redo->add_undo_method(p_curve.ptr(), other_setter, index, other_start);
	}
	undo_redo->commit_action();
}

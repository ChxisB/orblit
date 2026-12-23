/**************************************************************************/
/*  path_spatial_editor_input.cpp                                         */

#include "core/math/geometry_spatial.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/scene/spatial/path_spatial_editor_plugin.h"
#include "editor/scene/spatial/path_spatial_rules.h"
#include "editor/settings/editor_settings.h"
#include "scene/debugger/view_spatial_controller.h"
#include "scene/resources/curve.h"
#include "scene/ui/button.h"

// How close on screen a click has to be, in pixels.
static constexpr int PATH_SPATIAL_CLICK_REACH = 10;

// Alt and the left button orbit the view in these navigation schemes.
static bool path_spatial_is_navigation_click(const Ref<InputEventMouseButton> &p_button) {
	if (!p_button->is_pressed() || p_button->get_button_index() != MouseButton::LEFT) {
		return false;
	}
	const int scheme = GET_EDITOR_SETTING("editors/spatial/navigation/navigation_scheme");
	return (scheme == View3DController::NAV_SCHEME_MAYA || scheme == View3DController::NAV_SCHEME_MODO) && p_button->is_alt_pressed();
}

static bool path_spatial_reaches_any(const Vector<Vector2> &p_screen, const Point2 &p_mouse) {
	for (const Vector2 &at : p_screen) {
		if (at.distance_to(p_mouse) < PATH_SPATIAL_CLICK_REACH) {
			return true;
		}
	}
	return false;
}

static Vector<Vector2> path_spatial_on_screen(Entity3DEditorViewport *p_viewport, const Transform3D &p_to_global, const Vector<Vector3> &p_points) {
	Vector<Vector2> screen;
	screen.resize(p_points.size());
	Vector2 *out = screen.ptrw();
	for (const Vector3 &point : p_points) {
		*out++ = p_viewport->point_to_screen(p_to_global.xform(point));
	}
	return screen;
}

static Vector<Vector3> path_spatial_points(const Ref<Curve3D> &p_curve) {
	Vector<Vector3> points;
	points.resize(p_curve->get_point_count());
	for (int i = 0; i < points.size(); i++) {
		points.write[i] = p_curve->get_point_position(i);
	}
	return points;
}

Entity3DEditorViewport *Path3DEditorPlugin::_viewport_of(const Camera3D *p_camera) const {
	for (uint32_t i = 0; i < Entity3DEditor::VIEWPORTS_COUNT; i++) {
		Entity3DEditorViewport *viewport = Entity3DEditor::get_singleton()->get_editor_viewport(i);
		if (viewport->get_camera_3d() == p_camera) {
			return viewport;
		}
	}
	return nullptr;
}

EditorPlugin::AfterGUIInput Path3DEditorPlugin::forward_3d_gui_input(Camera3D *p_camera, const Ref<InputEvent> &p_event) {
	if (!path || path->get_curve().is_null()) {
		return AFTER_GUI_INPUT_PASS;
	}
	const Ref<InputEventMouseButton> button = p_event;
	if (button.is_null() || path_spatial_is_navigation_click(button)) {
		return AFTER_GUI_INPUT_PASS;
	}

	Entity3DEditorViewport *viewport = _viewport_of(p_camera);
	RETURN_VALUE_IF_NULL(viewport, AFTER_GUI_INPUT_PASS);

	if (!button->is_pressed()) {
		return AFTER_GUI_INPUT_PASS;
	}

	const Point2 mouse = button->get_position();
	const MouseButton index = button->get_button_index();
	const bool left = index == MouseButton::LEFT;
	if (left && (_is_mode(MODE_CREATE) || (_is_mode(MODE_EDIT) && button->is_command_or_control_pressed()))) {
		return _add_at_click(viewport, p_camera, mouse);
	}
	if ((left && _is_mode(MODE_DELETE)) || (index == MouseButton::RIGHT && _is_mode(MODE_EDIT))) {
		return _delete_at_click(viewport, mouse);
	}
	return AFTER_GUI_INPUT_PASS;
}

// Splits the curve where it was clicked. Returns false when no edge was.
bool Path3DEditorPlugin::_split_at_click(Entity3DEditorViewport *p_viewport, const Point2 &p_mouse, const Vector<Vector3> &p_tessellated, int p_hit_segment, int p_hit_edge) {
	if (p_hit_segment < 0) {
		return false;
	}
	const Transform3D to_global = path->get_global_transform();
	const Vector3 ray_from = p_viewport->get_ray_pos(p_mouse);
	const Vector3 ray_end = ray_from + p_viewport->get_ray(p_mouse) * 4096;
	Vector3 on_ray;
	Vector3 on_edge;
	Geometry3D::get_closest_points_between_segments(ray_from, ray_end, to_global.xform(p_tessellated[p_hit_edge]), to_global.xform(p_tessellated[p_hit_edge + 1]), on_ray, on_edge);

	const Ref<Curve3D> curve = path->get_curve();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Split Path"));
	undo_redo->add_do_method(curve.ptr(), "add_point", to_global.affine_inverse().xform(on_edge), Vector3(), Vector3(), p_hit_segment + 1);
	undo_redo->add_undo_method(curve.ptr(), "remove_point", p_hit_segment + 1);
	undo_redo->commit_action();
	return true;
}

EditorPlugin::AfterGUIInput Path3DEditorPlugin::_add_at_click(Entity3DEditorViewport *p_viewport, Camera3D *p_camera, const Point2 &p_mouse) {
	const Ref<Curve3D> curve = path->get_curve();
	const Transform3D to_global = path->get_global_transform();
	const Vector<Vector3> tessellated = curve->tessellate();
	const Vector<Vector3> points = path_spatial_points(curve);

	if (tessellated.size() >= 2) {
		// A click on a point is left to the gizmo.
		if (path_spatial_reaches_any(path_spatial_on_screen(p_viewport, to_global, points), p_mouse)) {
			return AFTER_GUI_INPUT_PASS;
		}
		const Vector<Vector2> screen = path_spatial_on_screen(p_viewport, to_global, tessellated);
		const path_spatial_rules::EdgeHit hit = path_spatial_rules::nearest_edge(tessellated, points, screen, p_mouse, PATH_SPATIAL_CLICK_REACH);
		if (_split_at_click(p_viewport, p_mouse, tessellated, hit.segment, hit.edge)) {
			return AFTER_GUI_INPUT_STOP;
		}
	}

	// The new point goes as deep as the last one.
	const Vector3 origin = points.is_empty() ? path->get_transform().get_origin() : to_global.xform(points[points.size() - 1]);
	const Vector3 ray_from = p_viewport->get_ray_pos(p_mouse);
	const Vector3 ray_dir = p_viewport->get_ray(p_mouse);
	if (snap_to_collider) {
		pending_point = { true, ray_from, ray_dir * p_camera->get_far(), origin, p_camera };
		return AFTER_GUI_INPUT_STOP;
	}

	const Plane facing(p_camera->get_transform().basis.get_column(2), origin);
	Vector3 hit;
	if (!facing.intersects_ray(ray_from, ray_dir, &hit)) {
		return AFTER_GUI_INPUT_PASS;
	}
	_commit_appended_point(hit);
	return AFTER_GUI_INPUT_STOP;
}

// Removes the point, or resets the control or tilt handle, that was clicked.
bool Path3DEditorPlugin::_delete_at_point(int p_index, const Vector<Vector2> &p_screen, const Point2 &p_mouse) {
	// The screen positions are of the point, its out, in and tilt handles.
	int target = 0;
	while (target < p_screen.size() && p_screen[target].distance_to(p_mouse) >= PATH_SPATIAL_CLICK_REACH) {
		target++;
	}
	if (target == p_screen.size()) {
		return false;
	}

	const Ref<Curve3D> curve = path->get_curve();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	switch (target) {
		case 0: {
			undo_redo->create_action(TTR("Remove Path Point"));
			undo_redo->add_do_method(curve.ptr(), "remove_point", p_index);
			undo_redo->add_undo_method(curve.ptr(), "add_point", curve->get_point_position(p_index), curve->get_point_in(p_index), curve->get_point_out(p_index), p_index);
		} break;
		case 1: {
			undo_redo->create_action(TTR("Reset Out-Control Point"));
			undo_redo->add_do_method(curve.ptr(), "set_point_out", p_index, Vector3());
			undo_redo->add_undo_method(curve.ptr(), "set_point_out", p_index, curve->get_point_out(p_index));
		} break;
		case 2: {
			undo_redo->create_action(TTR("Reset In-Control Point"));
			undo_redo->add_do_method(curve.ptr(), "set_point_in", p_index, Vector3());
			undo_redo->add_undo_method(curve.ptr(), "set_point_in", p_index, curve->get_point_in(p_index));
		} break;
		default: {
			undo_redo->create_action(TTR("Reset Point Tilt"));
			undo_redo->add_do_method(curve.ptr(), "set_point_tilt", p_index, 0.0f);
			undo_redo->add_undo_method(curve.ptr(), "set_point_tilt", p_index, curve->get_point_tilt(p_index));
		} break;
	}
	undo_redo->commit_action();
	return true;
}

EditorPlugin::AfterGUIInput Path3DEditorPlugin::_delete_at_click(Entity3DEditorViewport *p_viewport, const Point2 &p_mouse) {
	const float disk_size = GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_settings/path3d_tilt_disk_size");
	const Ref<Curve3D> curve = path->get_curve();
	for (int i = 0; i < curve->get_point_count(); i++) {
		const Vector3 position = curve->get_point_position(i);
		const Vector3 up = curve->get_point_baked_posture(i, true).get_column(1);
		const Vector<Vector3> targets{ position, position + curve->get_point_out(i), position + curve->get_point_in(i), position + up * disk_size };
		if (_delete_at_point(i, path_spatial_on_screen(p_viewport, path->get_global_transform(), targets), p_mouse)) {
			return AFTER_GUI_INPUT_STOP;
		}
	}
	return AFTER_GUI_INPUT_PASS;
}

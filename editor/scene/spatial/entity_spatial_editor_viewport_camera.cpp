/**************************************************************************/
/*  entity_spatial_editor_viewport_camera.cpp                             */

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "core/string/translation_system.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_editor_constants.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/ui/check_box.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup_menu.h"
#include "systems/rendering/rendering_system.h"

using namespace Entity3DEditorConstants;

namespace {

// A drag of the piloted camera is one undo step. It ends when the camera has rested for this long.
constexpr double PILOT_IDLE_COMMIT_S = 0.15;

} //namespace

void Entity3DEditorViewport::_view_settings_confirmed(real_t in_interp_delta) {
	// The fov setting of the View menu applies once the override multiplier is back at 1.
	view_3d_controller->cursor.fov_scale = 1.0;
	view_3d_controller->update_camera(in_interp_delta);
}

void Entity3DEditorViewport::_cursor_interpolated() {
	last_camera_transform = view_3d_controller->interp_to_camera_transform();
	_drive_camera_from_cursor();
	_update_camera_projection();

	update_transform_gizmo_view();
	Control *const redrawn[] = { rotation_control, position_control, look_control, surface };
	for (Control *control : redrawn) {
		control->queue_redraw();
	}
	spatial_editor->update_grid();
}

void Entity3DEditorViewport::_drive_camera_from_cursor() {
	if (previewing_camera) {
		if (previewing && pilot_preview_enabled) {
			pilot_undo_idle_time = 0.0;
			_pilot_ensure_undo_session();
			previewing->set_global_transform(last_camera_transform);
		}
		return;
	}
	camera->set_global_transform(last_camera_transform);
}

void Entity3DEditorViewport::_update_camera_projection() {
	if (view_3d_controller->is_orthogonal()) {
		// The visible height matches what a perspective view shows at the distance of the cursor.
		const float half_fov = Math::deg_to_rad(get_fov()) / 2.0;
		const float height = 2.0 * view_3d_controller->cursor.distance * Math::tan(half_fov);
		camera->set_orthogonal(height, get_znear(), get_zfar());
	} else {
		camera->set_perspective(get_fov(), get_znear(), get_zfar());
	}
	view_3d_controller->set_z_near(get_znear());
	view_3d_controller->set_z_far(get_zfar());
}

void Entity3DEditorViewport::_pilot_ensure_undo_session() {
	if (pilot_undo_session_active || !previewing) {
		return;
	}
	pilot_undo_session_active = true;
	pilot_undo_idle_time = 0.0;
	pilot_undo_initial_transform = previewing->get_global_transform();
}

void Entity3DEditorViewport::_pilot_commit_undo_session() {
	if (!pilot_undo_session_active) {
		return;
	}
	pilot_undo_session_active = false;
	pilot_undo_idle_time = 0.0;
	if (!previewing) {
		return;
	}

	const Transform3D current = previewing->get_global_transform();
	if (current.is_equal_approx(pilot_undo_initial_transform)) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Move Camera \"%s\""), previewing->get_name()), UndoRedo::MERGE_ENDS);
	undo_redo->add_do_method(previewing, "set_global_transform", current);
	undo_redo->add_undo_method(previewing, "set_global_transform", pilot_undo_initial_transform);
	undo_redo->commit_action(false);
}

void Entity3DEditorViewport::_pilot_tick_undo_session(real_t in_delta_arg) {
	if (!pilot_undo_session_active) {
		return;
	}
	pilot_undo_idle_time += in_delta_arg;
	if (pilot_undo_idle_time > PILOT_IDLE_COMMIT_S) {
		_pilot_commit_undo_session();
	}
}

bool Entity3DEditorViewport::_camera_moved_externally() const {
	if (previewing_camera && previewing) {
		return pilot_preview_enabled && !previewing->get_global_transform().is_equal_approx(last_camera_transform);
	}
	return !camera->get_global_transform().is_equal_approx(last_camera_transform);
}

void Entity3DEditorViewport::_apply_camera_transform_to_cursor() {
	if (!previewing_camera || !previewing) {
		_sync_cursor_from_transform(camera->get_camera_transform());
		return;
	}
	if (pilot_preview_enabled) {
		_sync_cursor_from_transform(previewing->get_global_transform());
	}
}

void Entity3DEditorViewport::_sync_cursor_from_transform(const Transform3D &in_transform) {
	View3DController::Cursor &cursor = view_3d_controller->cursor;
	const Basis &basis = in_transform.basis;
	const Vector3 euler = basis.get_euler();

	cursor.eye_pos_x = in_transform.origin.x;
	cursor.eye_pos_y = in_transform.origin.y;
	cursor.eye_pos_z = in_transform.origin.z;
	cursor.x_rot = -euler.x;
	cursor.y_rot = -euler.y;
	cursor.unsnapped_x_rot = cursor.x_rot;
	cursor.unsnapped_y_rot = cursor.y_rot;

	// A parallel view has no real distance, so the focus point sits half way through the depth range.
	const real_t distance = view_3d_controller->is_orthogonal() ? (get_zfar() - get_znear()) / 2.0 : cursor.distance;
	const Vector3 backward = basis.get_column(2);
	cursor.pos_x = in_transform.origin.x - backward.x * distance;
	cursor.pos_y = in_transform.origin.y - backward.y * distance;
	cursor.pos_z = in_transform.origin.z - backward.z * distance;
}

void Entity3DEditorViewport::_watch_preview_camera(Camera3D *in_camera) {
	in_camera->connect(SCENE_NAME(stage_exiting), member_callable(this, &Entity3DEditorViewport::_preview_exited_scene));
	in_camera->connect(CoreStringName(property_list_changed), member_callable(this, &Entity3DEditorViewport::_preview_camera_property_changed));
}

void Entity3DEditorViewport::_unwatch_preview_camera(Camera3D *in_camera) {
	in_camera->disconnect(SCENE_NAME(stage_exiting), member_callable(this, &Entity3DEditorViewport::_preview_exited_scene));
	in_camera->disconnect(CoreStringName(property_list_changed), member_callable(this, &Entity3DEditorViewport::_preview_camera_property_changed));
}

void Entity3DEditorViewport::_attach_preview_camera(Camera3D *in_camera) {
	previewing = in_camera;
	_watch_preview_camera(in_camera);
	RS::get_singleton()->viewport_attach_camera(viewport->get_viewport_rid(), in_camera->get_camera());
	_sync_cursor_from_transform(in_camera->get_global_transform());
	view_3d_controller->update_camera(0);
}

void Entity3DEditorViewport::_preview_exited_scene() {
	// The button is cut off while it resets, so only the explicit call leaves the preview.
	preview_camera->disconnect(SCENE_NAME(toggled), member_callable(this, &Entity3DEditorViewport::_toggle_camera_preview));
	preview_camera->set_pressed(false);
	_toggle_camera_preview(false);
	preview_camera->connect(SCENE_NAME(toggled), member_callable(this, &Entity3DEditorViewport::_toggle_camera_preview));
	view_display_menu->show();
}

void Entity3DEditorViewport::_preview_camera_property_changed() {
	if (previewing) {
		surface->queue_redraw();
	}
}

void Entity3DEditorViewport::_toggle_camera_preview(bool in_activate) {
	RETURN_IF(in_activate && !preview);
	RETURN_IF(!in_activate && !previewing);

	emit_signal(CACHED_NAME("clicked"));
	previewing_camera = in_activate;
	_update_navigation_controls_visibility();

	if (in_activate) {
		_enter_camera_preview();
	} else {
		_leave_camera_preview();
	}
	surface->queue_redraw();
	spatial_editor->update_view_fill();
}

void Entity3DEditorViewport::_enter_camera_preview() {
	_attach_preview_camera(preview);
	pilot_camera->show();
	// Shift while clicking Preview also starts piloting.
	const bool pilot_too = Input::get_singleton()->is_key_pressed(Key::SHIFT);
	if (pilot_too) {
		pilot_camera->set_pressed(true);
	}
}

void Entity3DEditorViewport::_leave_camera_preview() {
	_pilot_commit_undo_session();
	_unwatch_preview_camera(previewing);
	previewing = nullptr;
	_attach_editor_camera();

	pilot_preview_enabled = false;
	pilot_camera->set_pressed(false);
	pilot_camera->hide();
	if (!preview) {
		preview_camera->hide();
	}

	// The cursor picks up the view of the scene camera, so the editor camera carries on from where the preview left it.
	_apply_camera_transform_to_cursor();
	view_3d_controller->update_camera(0);
	last_camera_transform = camera->get_global_transform();
}

void Entity3DEditorViewport::_attach_editor_camera() {
	RS::get_singleton()->viewport_attach_camera(viewport->get_viewport_rid(), camera->get_camera());
}

void Entity3DEditorViewport::_toggle_pilot_preview(bool in_activate) {
	if (!in_activate) {
		_pilot_commit_undo_session();
	}
	pilot_preview_enabled = in_activate;
	if (in_activate && previewing) {
		_sync_cursor_from_transform(previewing->get_global_transform());
		view_3d_controller->update_camera(0);
	}
}

void Entity3DEditorViewport::_toggle_cinema_preview(bool in_activate) {
	previewing_cinema = in_activate;
	_update_navigation_controls_visibility();
	if (previewing_cinema) {
		spatial_editor->update_view_fill();
		return;
	}

	if (previewing) {
		previewing->disconnect(SCENE_NAME(stage_exited), member_callable(this, &Entity3DEditorViewport::_preview_exited_scene));
		previewing->disconnect(CoreStringName(property_list_changed), member_callable(this, &Entity3DEditorViewport::_preview_camera_property_changed));
	}
	previewing = nullptr;
	_attach_editor_camera();
	preview_camera->set_pressed(false);
	preview_camera->set_visible(preview != nullptr);
	view_display_menu->show();
	surface->queue_redraw();
	spatial_editor->update_view_fill();
}

void Entity3DEditorViewport::set_can_preview(Camera3D *in_preview) {
	preview = in_preview;
	if (!preview_camera->is_pressed() && !previewing_cinema) {
		preview_camera->set_visible(in_preview);
	}
}

void Entity3DEditorViewport::switch_preview_camera(Camera3D *in_new_camera) {
	if (!previewing_camera || !previewing || !in_new_camera || in_new_camera == previewing) {
		return;
	}

	_pilot_commit_undo_session();
	_unwatch_preview_camera(previewing);
	_attach_preview_camera(in_new_camera);
	surface->queue_redraw();
}

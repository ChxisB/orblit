/**************************************************************************/
/*  path_spatial_editor_plugin.cpp                                        */

#include "path_spatial_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/curve.h"
#include "scene/stage/stage.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/menu_button.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "systems/physics_spatial/direct_states/physics_direct_space_state_spatial.h"
#endif // PHYSICS_SPATIAL_DISABLED

Path3DEditorPlugin::Path3DEditorPlugin() {
	singleton = this;

	path_3d_gizmo_plugin.instantiate();
	Entity3DEditor::get_singleton()->add_gizmo_plugin(path_3d_gizmo_plugin);

	topmenu_bar = heap_new(HBoxContainer);
	topmenu_bar->hide();
	_build_toolbar();

	create_curve_button = heap_new(Button);
	create_curve_button->set_text(TTR("Create Curve"));
	create_curve_button->hide();
	create_curve_button->connect(SCENE_NAME(pressed), member_callable(this, &Path3DEditorPlugin::_create_curve));
	topmenu_bar->add_child(create_curve_button);

	_build_options_menu();
	mode_buttons[MODE_EDIT]->set_pressed_no_signal(true);

	topmenu_bar->connect(SCENE_NAME(theme_changed), member_callable(this, &Path3DEditorPlugin::_update_theme));
	Entity3DEditor::get_singleton()->add_control_to_menu_panel(topmenu_bar);
}

void Path3DEditorPlugin::_build_toolbar() {
	toolbar = heap_new(HBoxContainer);
	topmenu_bar->add_child(toolbar);

	const String add_point_hint = vformat(TTR("%s+Click: Add Point"), keycode_get_string((Key)KeyModifierMask::CMD_OR_CTRL));
	mode_buttons[MODE_EDIT] = _add_mode_button(TTR("Select Points") + "\n" + TTR("Shift+Click: Select multiple Points") + "\n" + add_point_hint + "\n" + TTR("Right Click: Delete Point"), MODE_EDIT);
	mode_buttons[MODE_EDIT]->set_accessibility_name(TTRC("Select Points"));

	mode_buttons[MODE_EDIT_CURVE] = _add_mode_button(TTR("Select Control Points") + "\n" + TTR("Shift+Click: Drag out Control Points"), MODE_EDIT_CURVE);
	mode_buttons[MODE_EDIT_CURVE]->set_accessibility_name(TTRC("Select Control Points"));

	mode_buttons[MODE_EDIT_TILT] = _add_mode_button(TTR("Select Tilt Handles"), MODE_EDIT_TILT);

	mode_buttons[MODE_CREATE] = _add_mode_button(TTR("Add Point (in empty space)") + "\n" + TTR("Split Segment (in curve)"), MODE_CREATE);
	mode_buttons[MODE_CREATE]->set_accessibility_name(TTRC("Add Point (in empty space)"));

	mode_buttons[MODE_DELETE] = _add_mode_button(TTR("Delete Point"), MODE_DELETE);

	curve_closed = _add_button(TTR("Close Curve"));
	curve_closed->connect(SCENE_NAME(pressed), member_callable(this, &Path3DEditorPlugin::_toggle_closed_curve));

	curve_clear_points = _add_button(TTR("Clear Points"));
	curve_clear_points->connect(SCENE_NAME(pressed), member_callable(this, &Path3DEditorPlugin::_confirm_clear_points));

	clear_points_dialog = heap_new(ConfirmationDialog);
	clear_points_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	clear_points_dialog->set_title(TTR("Please Confirm..."));
	clear_points_dialog->set_text(TTR("Remove all curve points?"));
	clear_points_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &Path3DEditorPlugin::_clear_points));
	toolbar->add_child(clear_points_dialog);

	handle_menu = heap_new(MenuButton);
	handle_menu->set_flat(false);
	handle_menu->set_theme_type_variation("FlatMenuButton");
	handle_menu->set_text(TTR("Options"));
	toolbar->add_child(handle_menu);
}

void Path3DEditorPlugin::_build_options_menu() {
	PopupMenu *menu = handle_menu->get_popup();
	// In the order of HandleOption.
	const struct {
		String label;
		bool checked;
	} options[] = {
		{ TTR("Mirror Handle Angles"), mirror_handle_angle },
		{ TTR("Mirror Handle Lengths"), mirror_handle_length },
		{ TTR("Snap to Colliders"), snap_to_collider },
	};
	for (const auto &option : options) {
		menu->add_check_item(option.label);
		menu->set_item_checked(menu->get_item_count() - 1, option.checked);
	}
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &Path3DEditorPlugin::_handle_option_pressed));
}

Button *Path3DEditorPlugin::_add_button(const String &p_tooltip) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	button->set_tooltip_text(p_tooltip);
	toolbar->add_child(button);
	return button;
}

Button *Path3DEditorPlugin::_add_mode_button(const String &p_tooltip, Mode p_mode) {
	Button *button = _add_button(p_tooltip);
	button->set_toggle_mode(true);
	button->connect(SCENE_NAME(pressed), member_callable(this, &Path3DEditorPlugin::_mode_changed).bind(p_mode));
	return button;
}

void Path3DEditorPlugin::_update_theme() {
	const struct {
		Button *button;
		StringName icon;
	} icons[] = {
		{ mode_buttons[MODE_EDIT], CACHED_NAME("CurveEdit") },
		{ mode_buttons[MODE_EDIT_CURVE], CACHED_NAME("CurveCurve") },
		{ mode_buttons[MODE_EDIT_TILT], CACHED_NAME("CurveTilt") },
		{ mode_buttons[MODE_CREATE], CACHED_NAME("CurveCreate") },
		{ mode_buttons[MODE_DELETE], CACHED_NAME("CurveDelete") },
		{ curve_closed, CACHED_NAME("CurveClose") },
		{ curve_clear_points, CACHED_NAME("Clear") },
		{ create_curve_button, CACHED_NAME("Curve3D") },
	};
	for (const auto &entry : icons) {
		entry.button->set_button_icon(topmenu_bar->get_editor_theme_icon(entry.icon));
	}
}

bool Path3DEditorPlugin::_is_mode(Mode p_mode) const {
	return mode_buttons[p_mode]->is_pressed();
}

String Path3DEditorPlugin::get_plugin_name() const {
	return "Path3D";
}

void Path3DEditorPlugin::edit(Object *p_object) {
	const Callable on_curve_changed = member_callable(this, &Path3DEditorPlugin::_update_toolbar);
	if (path) {
		path->disconnect("curve_changed", on_curve_changed);
	}

	path = Object::cast_to<Path3D>(p_object);
	// The gizmo points at the previous path, which can be freed with its scene.
	// A click would use it after that.
	dragged_gizmo.unref();

	if (path) {
		path->connect("curve_changed", on_curve_changed);
	}
	_update_toolbar();
	update_overlays();
}

bool Path3DEditorPlugin::handles(Object *p_object) const {
	return p_object->is_class("Path3D");
}

void Path3DEditorPlugin::make_visible(bool p_visible) {
	if (p_visible) {
		topmenu_bar->show();
	} else {
		topmenu_bar->hide();
		path = nullptr;
	}
	set_step_enabled(p_visible);
}

void Path3DEditorPlugin::update_handles() {
	if (dragged_gizmo.is_valid()) {
		member_callable(dragged_gizmo.ptr(), &Path3DGizmo::redraw).call_deferred();
	}
}

void Path3DEditorPlugin::_update_toolbar() {
	if (!path) {
		return;
	}
	const bool has_curve = path->get_curve().is_valid();
	toolbar->set_visible(has_curve);
	create_curve_button->set_visible(!has_curve);
}

void Path3DEditorPlugin::_mode_changed(int p_mode) {
	for (int i = 0; i < MODE_MAX; i++) {
		mode_buttons[i]->set_pressed_no_signal(i == p_mode);
	}
	Entity3DEditor::get_singleton()->clear_subgizmo_selection();
}

void Path3DEditorPlugin::_toggle_closed_curve() {
	const Ref<Curve3D> curve = path->get_curve();
	if (curve.is_null() || curve->get_point_count() < 2) {
		return;
	}
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Toggle Open/Closed Curve"));
	undo_redo->add_do_method(curve.ptr(), "set_closed", !curve->is_closed());
	undo_redo->add_undo_method(curve.ptr(), "set_closed", curve->is_closed());
	undo_redo->commit_action();
}

void Path3DEditorPlugin::_handle_option_pressed(int p_option) {
	PopupMenu *menu = handle_menu->get_popup();
	switch (p_option) {
		case HANDLE_OPTION_ANGLE: {
			mirror_handle_angle = !menu->is_item_checked(p_option);
			menu->set_item_checked(p_option, mirror_handle_angle);
			// Lengths can only be mirrored along with angles.
			menu->set_item_disabled(HANDLE_OPTION_LENGTH, !mirror_handle_angle);
		} break;
		case HANDLE_OPTION_LENGTH: {
			mirror_handle_length = !menu->is_item_checked(p_option);
			menu->set_item_checked(p_option, mirror_handle_length);
		} break;
		case HANDLE_OPTION_SNAP_COLLIDER: {
			snap_to_collider = !menu->is_item_checked(p_option);
			menu->set_item_checked(p_option, snap_to_collider);
		} break;
	}
}

void Path3DEditorPlugin::_create_curve() {
	RETURN_IF_NULL(path);

	Ref<Curve3D> curve;
	curve.instantiate();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Create Curve in Path3D"));
	undo_redo->add_do_property(path, "curve", curve);
	undo_redo->add_undo_property(path, "curve", Ref<Curve3D>());
	undo_redo->add_do_method(this, "_update_toolbar");
	undo_redo->add_undo_method(this, "_update_toolbar");
	undo_redo->commit_action();
}

void Path3DEditorPlugin::_confirm_clear_points() {
	if (!path || path->get_curve().is_null() || path->get_curve()->get_point_count() == 0) {
		return;
	}
	clear_points_dialog->reset_size();
	clear_points_dialog->popup_centered();
}

void Path3DEditorPlugin::_clear_points() {
	const PackedVector3Array points = path->get_curve()->get_points().duplicate();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Clear Curve Points"));
	undo_redo->add_do_method(this, "_clear_curve_points");
	undo_redo->add_undo_method(this, "_restore_curve_points", points);
	undo_redo->commit_action();
}

void Path3DEditorPlugin::_clear_curve_points() {
	if (!path || path->get_curve().is_null() || path->get_curve()->get_point_count() == 0) {
		return;
	}
	const Ref<Curve3D> curve = path->get_curve();
	Entity3DEditor::get_singleton()->clear_subgizmo_selection(path);
	curve->set_closed(false);
	curve->clear_points();
}

void Path3DEditorPlugin::_restore_curve_points(const PackedVector3Array &p_points) {
	if (!path || path->get_curve().is_null()) {
		return;
	}
	const Ref<Curve3D> curve = path->get_curve();
	if (curve->get_point_count() > 0) {
		curve->clear_points();
	}
	// Each point is stored as its in handle, its out handle and its position.
	for (int i = 0; i < p_points.size(); i += 3) {
		curve->add_point(p_points[i + 2], p_points[i], p_points[i + 1]);
	}
}

void Path3DEditorPlugin::_commit_appended_point(const Vector3 &p_global) {
	const Ref<Curve3D> curve = path->get_curve();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Add Point to Curve"));
	undo_redo->add_do_method(curve.ptr(), "add_point", path->get_global_transform().affine_inverse().xform(p_global), Vector3(), Vector3(), -1);
	undo_redo->add_undo_method(curve.ptr(), "remove_point", curve->get_point_count());
	undo_redo->commit_action();
}

// A click that waited for the physics frame lands on what it hits, or else on
// the plane through its depth that faces the camera.
void Path3DEditorPlugin::_place_pending_point() {
	// The selection may have moved on since the click.
	if (!path || path->get_curve().is_null()) {
		return;
	}
	PhysicsDirectSpaceState3D *space = get_stage()->get_root()->get_world_3d()->get_direct_space_state();
	if (!space) {
		return;
	}
	PS3DT::RayParameters query;
	query.from = pending_point.ray_from;
	query.to = query.from + pending_point.ray;
	PS3DT::RayResult result;
	if (space->intersect_ray(query, result)) {
		_commit_appended_point(result.position);
		return;
	}
	const Plane facing(pending_point.camera->get_transform().basis.get_column(2), pending_point.depth);
	Vector3 hit;
	if (facing.intersects_ray(query.from, pending_point.ray, &hit)) {
		_commit_appended_point(hit);
	}
}

void Path3DEditorPlugin::_apply_pending_drag() {
	// The path may have been deselected or freed since the drag moved.
	if (path) {
		const Vector<Ref<Entity3DGizmo>> gizmos = path->get_gizmos();
		for (Ref<EditorEntity3DGizmo> gizmo : gizmos) {
			if (gizmo.is_valid()) {
				dragged_gizmo = gizmo;
				break;
			}
		}
	}
	if (path && dragged_gizmo.is_valid()) {
		in_physics_frame = true;
		dragged_gizmo->set_handle(pending_drag.point, false, pending_drag.camera, pending_drag.mouse);
		in_physics_frame = false;
	}
	pending_drag.waiting = false;
}

void Path3DEditorPlugin::_notification(int p_what) {
	switch (p_what) {
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (path && EditorSettings::get_singleton()->check_changed_settings_in_group("editors/spatial_gizmos/gizmo_settings")) {
				path->update_gizmos();
			}
		} break;
		case NOTIFICATION_STEP: {
			if (pending_point.waiting) {
				pending_point.waiting = false;
				_place_pending_point();
			}
			if (pending_drag.waiting) {
				_apply_pending_drag();
			}
		} break;
	}
}

void Path3DEditorPlugin::register_members() {
	ClassRegistry::bind_method(D_METHOD("_update_toolbar"), &Path3DEditorPlugin::_update_toolbar);
	ClassRegistry::bind_method(D_METHOD("_clear_curve_points"), &Path3DEditorPlugin::_clear_curve_points);
	ClassRegistry::bind_method(D_METHOD("_restore_curve_points"), &Path3DEditorPlugin::_restore_curve_points);
}

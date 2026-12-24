/**************************************************************************/
/*  runtime_entity_select_camera.cpp                                      */

#ifdef DEBUG_ENABLED

#include "core/config/engine.h"
#include "core/debugger/debugger_marshalls.h"
#include "core/input/input_event.h"
#include "core/object/callable_mp.h"
#include "scene/debugger/runtime_entity_select.h"
#include "scene/debugger/selection_geometry.h"
#include "scene/planar/camera_planar.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

#ifndef SPATIAL_DISABLED
#include "scene/spatial/camera_spatial.h"
#endif

#ifndef PLANAR_DISABLED
// Where the game is looking, so taking over the camera does not jump.
static Vector2 _runtime_select_game_offset(const Window *in_root) {
	const Camera2D *camera = in_root->is_camera_2d_override_enabled() ? in_root->get_overridden_camera_2d() : in_root->get_camera_2d();
	if (!camera) {
		return Vector2();
	}
	// Camera2D::get_camera_transform() would be exact, but it does not give this.
	return camera->get_camera_screen_center() - (0.5 * in_root->get_visible_rect().size);
}
#endif // PLANAR_DISABLED

#ifndef SPATIAL_DISABLED
static Key _runtime_select_modifier_key(int in_setting) {
	const Key keys[] = { Key::NONE, Key::SHIFT, Key::ALT, Key::META, Key::CTRL };
	return in_setting >= 1 && in_setting <= 4 ? keys[in_setting] : Key::NONE;
}

static bool _runtime_select_modifier_held(const Ref<InputEventMouseButton> &in_button, Key in_modifier) {
	switch (in_modifier) {
		case Key::SHIFT:
			return in_button->is_shift_pressed();
		case Key::ALT:
			return in_button->is_alt_pressed();
		case Key::META:
			return in_button->is_meta_pressed();
		case Key::CTRL:
			return in_button->is_ctrl_pressed();
		default:
			return true;
	}
}

// The controller's cursor that looks where the game camera looks.
static View3DController::Cursor _runtime_select_cursor_at(const Camera3D *in_camera, real_t in_fov) {
	View3DController::Cursor cursor;
	Transform3D transform = in_camera->get_camera_transform();
	transform.translate_local(0, 0, -cursor.distance);
	cursor.pos_x = transform.origin.x;
	cursor.pos_y = transform.origin.y;
	cursor.pos_z = transform.origin.z;

	cursor.x_rot = -in_camera->get_global_rotation().x;
	cursor.y_rot = -in_camera->get_global_rotation().y;
	cursor.unsnapped_x_rot = cursor.x_rot;
	cursor.unsnapped_y_rot = cursor.y_rot;

	cursor.fov_scale = CLAMP(in_camera->get_fov() / in_fov, View3DControllerConsts::CAMERA_MIN_FOV_SCALE, View3DControllerConsts::CAMERA_MAX_FOV_SCALE);
	return cursor;
}
#endif // SPATIAL_DISABLED

void RuntimeEntitySelect::_set_camera_override_enabled(bool in_enabled) {
	camera_override = in_enabled;

	// The first time starts where the game looks. Later ones go back to where
	// the override was left.
	if (camera_first_override) {
		_reset_cameras();
		camera_first_override = false;
	} else if (in_enabled) {
		_restore_cameras();
	}
}

void RuntimeEntitySelect::_reset_cameras() {
#ifndef PLANAR_DISABLED
	_reset_camera_2d();
#endif
#ifndef SPATIAL_DISABLED
	_reset_camera_3d();
#endif
}

void RuntimeEntitySelect::_restore_cameras() {
#ifndef PLANAR_DISABLED
	_update_view_2d();
#endif
#ifndef SPATIAL_DISABLED
	Window *root = Stage::get_singleton()->get_root();
	RETURN_IF(!root->is_camera_3d_override_enabled());
	_place_override_camera_3d(root);
#endif
}

void RuntimeEntitySelect::_pan_callback(Vector2 in_scroll_vec, Ref<InputEvent> in_event) {
	const Vector2 scroll = in_scroll_vec / Stage::get_singleton()->get_root()->get_screen_transform().get_scale();
	view_2d_offset -= scroll / view_2d_zoom;

#ifndef PLANAR_DISABLED
	_update_view_2d();
#endif // PLANAR_DISABLED
}

// Zooms about the pointer, as the canvas editor does.
void RuntimeEntitySelect::_zoom_callback(float in_zoom_factor, Vector2 in_origin, Ref<InputEvent> in_event) {
	const real_t prev_zoom = view_2d_zoom;
	view_2d_zoom = CLAMP(view_2d_zoom * in_zoom_factor, VIEW_2D_MIN_ZOOM, VIEW_2D_MAX_ZOOM);
	view_2d_offset = SelectionGeometry::offset_after_zoom(view_2d_offset, prev_zoom, view_2d_zoom, _to_game_position(in_origin));

#ifndef PLANAR_DISABLED
	_update_view_2d();
#endif // PLANAR_DISABLED
}

#ifndef PLANAR_DISABLED
void RuntimeEntitySelect::_reset_camera_2d() {
	camera_first_override = true;
	const Window *root = Stage::get_singleton()->get_root();
	view_2d_offset = _runtime_select_game_offset(root);
	view_2d_zoom = 1;

	if (root->is_camera_2d_override_enabled()) {
		_update_view_2d();
	}
}

void RuntimeEntitySelect::_update_view_2d() {
	Window *root = Stage::get_singleton()->get_root();
	Camera2D *override_camera = root->get_override_camera_2d();
	RETURN_IF_NULL(override_camera);
	override_camera->set_anchor_mode(Camera2D::ANCHOR_MODE_FIXED_TOP_LEFT);
	override_camera->set_zoom(Vector2(view_2d_zoom, view_2d_zoom));
	override_camera->set_offset(view_2d_offset);

	ci_manipulator->set_zoom(view_2d_zoom);
	ci_manipulator->set_view_offset(view_2d_offset);

	_queue_selection_update();
}
#endif // PLANAR_DISABLED

#ifndef SPATIAL_DISABLED
void RuntimeEntitySelect::_setup_3d_view(const Dictionary &in_settings) {
	camera_fov = in_settings.get("editors/spatial/default_fov", 70);
	camera_znear = in_settings.get("editors/spatial/default_z_near", 0.05);
	camera_zfar = in_settings.get("editors/spatial/default_z_far", 4'000);
	freelook_modifier = _runtime_select_modifier_key(in_settings.get("editors/spatial/freelook/freelook_activation_modifier", 0));

	view_3d_controller.instantiate();
	_apply_freelook_settings(in_settings);
	_apply_navigation_settings(in_settings);
	view_3d_controller->connect("fov_scaled", member_callable(this, &RuntimeEntitySelect::_fov_scaled));
	view_3d_controller->connect("cursor_interpolated", member_callable(this, &RuntimeEntitySelect::_cursor_interpolated));
	_apply_3d_shortcuts(in_settings);
}

void RuntimeEntitySelect::_apply_freelook_settings(const Dictionary &in_settings) {
	view_3d_controller->set_freelook_scheme((View3DController::FreelookScheme)in_settings.get("editors/spatial/freelook/freelook_navigation_scheme", View3DController::FREELOOK_DEFAULT).operator int());
	view_3d_controller->set_freelook_base_speed(in_settings.get("editors/spatial/freelook/freelook_base_speed", 5));
	view_3d_controller->set_freelook_sensitivity(in_settings.get("editors/spatial/freelook/freelook_sensitivity", 0.25));
	view_3d_controller->set_freelook_inertia(in_settings.get("editors/spatial/freelook/freelook_inertia", 0));
	view_3d_controller->set_freelook_speed_zoom_link(in_settings.get("editors/spatial/freelook/freelook_speed_zoom_link", false));
	view_3d_controller->set_freelook_invert_y_axis(in_settings.get("editors/spatial/freelook/freelook_invert_y_axis", false));
}

void RuntimeEntitySelect::_apply_navigation_settings(const Dictionary &in_settings) {
	view_3d_controller->set_translation_sensitivity(in_settings.get("editors/spatial/navigation_feel/translation_sensitivity", 1));
	view_3d_controller->set_translation_inertia(in_settings.get("editors/spatial/navigation_feel/translation_inertia", 0));

	view_3d_controller->set_pan_mouse_button(in_settings.get("editors/spatial/navigation/pan_mouse_button", View3DController::NAV_MOUSE_BUTTON_MIDDLE));

	view_3d_controller->set_orbit_mouse_button(in_settings.get("editors/spatial/navigation/orbit_mouse_button", View3DController::NAV_MOUSE_BUTTON_MIDDLE));
	view_3d_controller->set_orbit_sensitivity(in_settings.get("editors/spatial/navigation_feel/orbit_sensitivity", 0.004));
	view_3d_controller->set_orbit_inertia(in_settings.get("editors/spatial/navigation_feel/orbit_inertia", 0));

	view_3d_controller->set_zoom_style(in_settings.get("editors/spatial/navigation/zoom_style", View3DController::ZOOM_VERTICAL));
	view_3d_controller->set_zoom_inertia(in_settings.get("editors/spatial/navigation_feel/zoom_inertia", 0));
	view_3d_controller->set_zoom_mouse_button(in_settings.get("editors/spatial/navigation/zoom_mouse_button", View3DController::NAV_MOUSE_BUTTON_MIDDLE));

	view_3d_controller->set_angle_snap_threshold(in_settings.get("editors/spatial/navigation_feel/angle_snap_threshold", 10));

	view_3d_controller->set_emulate_3_button_mouse(in_settings.get("editors/spatial/navigation/emulate_3_button_mouse", false));
	view_3d_controller->set_emulate_numpad(in_settings.get("editors/spatial/navigation/emulate_numpad", true));

	view_3d_controller->set_z_near(camera_znear);
	view_3d_controller->set_z_far(camera_zfar);

	view_3d_controller->set_invert_x_axis(in_settings.get("editors/spatial/navigation/invert_x_axis", false));
	view_3d_controller->set_invert_y_axis(in_settings.get("editors/spatial/navigation/invert_y_axis", false));

	view_3d_controller->set_warped_mouse_panning(in_settings.get("editors/spatial/navigation/warped_mouse_panning", true));
}

void RuntimeEntitySelect::_apply_3d_shortcuts(const Dictionary &in_settings) {
	freelook_toggle = DebuggerMarshalls::deserialize_key_shortcut(in_settings.get("spatial_editor/freelook_toggle", Array()).operator Array());
	if (freelook_toggle.is_valid()) {
		// The toggle is matched here, so it needs the numpad emulation itself.
		for (Ref<InputEventKey> key : freelook_toggle->get_events()) {
			if (key->get_physical_keycode() == Key::NONE) {
				key->set_keycode(view_3d_controller->emulate_numpad_key(key->get_keycode()));
			} else {
				key->set_physical_keycode(view_3d_controller->emulate_numpad_key(key->get_physical_keycode()));
			}
		}
	}

	const struct {
		View3DController::ShortcutName name;
		const char *setting;
	} shortcuts[] = {
		{ View3DController::SHORTCUT_FOV_DECREASE, "spatial_editor/decrease_fov" },
		{ View3DController::SHORTCUT_FOV_INCREASE, "spatial_editor/increase_fov" },
		{ View3DController::SHORTCUT_FOV_RESET, "spatial_editor/reset_fov" },
		{ View3DController::SHORTCUT_PAN_MOD_1, "spatial_editor/viewport_pan_modifier_1" },
		{ View3DController::SHORTCUT_PAN_MOD_2, "spatial_editor/viewport_pan_modifier_2" },
		{ View3DController::SHORTCUT_ORBIT_MOD_1, "spatial_editor/viewport_orbit_modifier_1" },
		{ View3DController::SHORTCUT_ORBIT_MOD_2, "spatial_editor/viewport_orbit_modifier_2" },
		{ View3DController::SHORTCUT_ORBIT_SNAP_MOD_1, "spatial_editor/viewport_orbit_snap_modifier_1" },
		{ View3DController::SHORTCUT_ORBIT_SNAP_MOD_2, "spatial_editor/viewport_orbit_snap_modifier_2" },
		{ View3DController::SHORTCUT_ZOOM_MOD_1, "spatial_editor/viewport_zoom_modifier_1" },
		{ View3DController::SHORTCUT_ZOOM_MOD_2, "spatial_editor/viewport_zoom_modifier_2" },
		{ View3DController::SHORTCUT_FREELOOK_FORWARD, "spatial_editor/freelook_forward" },
		{ View3DController::SHORTCUT_FREELOOK_BACKWARDS, "spatial_editor/freelook_backwards" },
		{ View3DController::SHORTCUT_FREELOOK_LEFT, "spatial_editor/freelook_left" },
		{ View3DController::SHORTCUT_FREELOOK_RIGHT, "spatial_editor/freelook_right" },
		{ View3DController::SHORTCUT_FREELOOK_UP, "spatial_editor/freelook_up" },
		{ View3DController::SHORTCUT_FREELOOK_DOWN, "spatial_editor/freelook_down" },
		{ View3DController::SHORTCUT_FREELOOK_SPEED_MOD, "spatial_editor/freelook_speed_modifier" },
		{ View3DController::SHORTCUT_FREELOOK_SLOW_MOD, "spatial_editor/freelook_slow_modifier" },
	};
	for (const auto &shortcut : shortcuts) {
		view_3d_controller->set_shortcut(shortcut.name, DebuggerMarshalls::deserialize_key_shortcut(in_settings.get(shortcut.setting, Array())));
	}
}

void RuntimeEntitySelect::_reset_camera_3d() {
	camera_first_override = true;

	Window *root = Stage::get_singleton()->get_root();
	const Camera3D *game_camera = root->is_camera_3d_override_enabled() ? root->get_overridden_camera_3d() : root->get_camera_3d();
	view_3d_controller->cursor = game_camera ? _runtime_select_cursor_at(game_camera, camera_fov) : View3DController::Cursor();

	if (root->is_camera_3d_override_enabled()) {
		view_3d_controller->update_camera();
		_place_override_camera_3d(root);
	}
}

void RuntimeEntitySelect::_place_override_camera_3d(Window *in_root) {
	Camera3D *camera = in_root->get_override_camera_3d();
	camera->set_transform(view_3d_controller->to_camera_transform());
	camera->set_perspective(camera_fov * view_3d_controller->cursor.fov_scale, camera_znear, camera_zfar);
}

void RuntimeEntitySelect::_move_override_camera_3d() {
	if (!Stage::get_singleton()->get_root()->is_camera_3d_override_enabled()) {
		return;
	}
	// Taken from the frame rate, as the time scale can be frozen.
	const double step = (1.0 / Engine::get_singleton()->get_frames_per_second());

	if (view_3d_controller->is_freelook_enabled()) {
		const InputEnabledScope input_enabled;
		view_3d_controller->update_freelook(step);
	}
	view_3d_controller->update_camera(step);
}

void RuntimeEntitySelect::_fov_scaled() {
	Camera3D *camera = Stage::get_singleton()->get_root()->get_override_camera_3d();
	camera->set_perspective(camera_fov * view_3d_controller->cursor.fov_scale, camera_znear, camera_zfar);
}

void RuntimeEntitySelect::_cursor_interpolated() {
	Window *root = Stage::get_singleton()->get_root();
	RETURN_IF(!root->is_camera_3d_override_enabled());
	root->get_override_camera_3d()->set_transform(view_3d_controller->interp_to_camera_transform());
}

// Returns whether the camera took the event.
bool RuntimeEntitySelect::_handle_3d_input(const Ref<InputEvent> &in_event) {
	Window *root = Stage::get_singleton()->get_root();
	RETURN_VALUE_IF(!root->is_camera_3d_override_enabled(), true);

	if (_navigate_3d(root, in_event)) {
		root->get_override_camera_3d()->set_transform(view_3d_controller->interp_to_camera_transform());
		return true;
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && button->get_button_index() == MouseButton::RIGHT) {
		return _set_freelook_from_button(button);
	}
	return _handle_freelook_key(in_event);
}

bool RuntimeEntitySelect::_navigate_3d(const Window *in_root, const Ref<InputEvent> &in_event) {
	const InputEnabledScope input_enabled;
	// A pixel short on each side, so warping works in maximized and fullscreen windows.
	return view_3d_controller->gui_input(in_event, Rect2(Vector2(1, 1), in_root->get_size() - Vector2(2, 2)));
}

// Holding the right button looks around, if the chosen modifier is held too.
bool RuntimeEntitySelect::_set_freelook_from_button(const Ref<InputEventMouseButton> &in_button) {
	const bool pressed = in_button->is_pressed();
	if (pressed && !_runtime_select_modifier_held(in_button, freelook_modifier)) {
		return false;
	}
	view_3d_controller->set_freelook_enabled(pressed);
	return true;
}

bool RuntimeEntitySelect::_handle_freelook_key(const Ref<InputEvent> &in_event) {
	if (_is_freelook_toggle(in_event)) {
		view_3d_controller->set_freelook_enabled(!view_3d_controller->is_freelook_enabled());
		return true;
	}

	const Ref<InputEventKey> key = in_event;
	if (key.is_valid() && key->get_physical_keycode() == Key::ESCAPE) {
		view_3d_controller->set_freelook_enabled(false);
		return true;
	}
	return false;
}

bool RuntimeEntitySelect::_is_freelook_toggle(const Ref<InputEvent> &in_event) const {
	if (freelook_toggle.is_null()) {
		return false;
	}
	for (const Ref<InputEventKey> key : freelook_toggle->get_events()) {
		if (key.is_valid() && in_event->is_match(key) && in_event->is_pressed()) {
			return true;
		}
	}
	return false;
}
#endif // SPATIAL_DISABLED

#endif // DEBUG_ENABLED

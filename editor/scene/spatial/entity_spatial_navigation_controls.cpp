/**************************************************************************/
/*  entity_spatial_navigation_controls.cpp                                */

#include "core/input/input.h"
#include "editor/editor_string_names.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "scene/resources/font.h"

namespace {

// The pointer id of the mouse. Touches have their own ids.
constexpr int MOUSE_POINTER_ID = 100;

bool is_inside_circle(const Vector2 &in_point, const Vector2 &in_size) {
	return in_point.distance_to(in_size / 2.0) < in_size.x / 2.0;
}

// A drag on a pad hides the pointer, so that the pad can be pushed past the screen edge.
bool capture_mouse_for_drag() {
	Input *input = Input::get_singleton();
	if (input->get_mouse_mode() != Input::MouseMode::MOUSE_MODE_VISIBLE) {
		return false;
	}
	input->set_mouse_mode(Input::MouseMode::MOUSE_MODE_CAPTURED);
	return true;
}

// Shows the pointer again at the place where the drag began. It reports whether a drag had hidden it.
bool release_captured_mouse(const Vector2i &in_return_to) {
	Input *input = Input::get_singleton();
	if (input->get_mouse_mode() != Input::MouseMode::MOUSE_MODE_CAPTURED) {
		return false;
	}
	input->set_mouse_mode(Input::MouseMode::MOUSE_MODE_VISIBLE);
	input->warp_mouse(in_return_to);
	return true;
}

} //namespace

void ViewportNavigationControl::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_DRAW:
			if (viewport != nullptr) {
				_draw();
				_update_navigation();
			}
			break;
		case NOTIFICATION_MOUSE_ENTER:
		case NOTIFICATION_MOUSE_EXIT:
			hovered = in_what == NOTIFICATION_MOUSE_ENTER;
			queue_redraw();
			break;
	}
}

void ViewportNavigationControl::_draw() {
	if (nav_mode == View3DController::NAV_MODE_NONE) {
		return;
	}

	const Vector2 center = get_size() / 2.0;
	const float radius = get_size().x / 2.0;
	const bool focused = focused_index != -1;

	draw_circle(center, radius, Color(0.5, 0.5, 0.5, focused || hovered ? 0.35 : 0.15));

	// The stick follows the pointer, but stays inside the pad.
	const Vector2 stick_pos = focused ? center.move_toward(focused_pos, radius) : center;
	const Color stick_color = focused ? Color(0.9, 0.9, 0.9, 0.9) : Color(0.5, 0.5, 0.5, 0.25);
	draw_circle(stick_pos, AXIS_CIRCLE_RADIUS, stick_color);
	draw_circle(stick_pos, AXIS_CIRCLE_RADIUS * 0.8, stick_color.darkened(0.4));
}

void ViewportNavigationControl::_process_click(int in_index, Vector2 in_position, bool in_pressed) {
	hovered = false;
	queue_redraw();

	if (focused_index != -1 && focused_index != in_index) {
		return;
	}

	if (!in_pressed) {
		focused_index = -1;
		release_captured_mouse(focused_mouse_start);
		return;
	}
	if (is_inside_circle(in_position, get_size())) {
		focused_pos = in_position;
		focused_index = in_index;
		queue_redraw();
	}
}

void ViewportNavigationControl::_process_drag(int in_index, Vector2 in_position, Vector2 in_relative_position) {
	if (focused_index != in_index) {
		return;
	}

	if (capture_mouse_for_drag()) {
		focused_mouse_start = in_position;
	}
	focused_pos += in_relative_position;
	queue_redraw();
}

void ViewportNavigationControl::gui_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && button->get_button_index() == MouseButton::LEFT) {
		_process_click(MOUSE_POINTER_ID, button->get_position(), button->is_pressed());
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		const Vector2 relative = viewport->view_3d_controller->get_warped_mouse_motion(motion, viewport->surface->get_global_rect());
		_process_drag(MOUSE_POINTER_ID, motion->get_global_position(), relative);
	}

	const Ref<InputEventScreenTouch> touch = in_event;
	if (touch.is_valid()) {
		_process_click(touch->get_index(), touch->get_position(), touch->is_pressed());
	}

	const Ref<InputEventScreenDrag> drag = in_event;
	if (drag.is_valid()) {
		_process_drag(drag->get_index(), drag->get_position(), drag->get_relative());
	}
}

void ViewportNavigationControl::_move_cursor(const Vector2 &in_direction, real_t in_speed) {
	const Transform3D camera_transform = viewport->camera->get_transform();

	Vector3 forward;
	if (viewport->view_3d_controller->get_freelook_scheme() == View3DController::FreelookScheme::FREELOOK_FULLY_AXIS_LOCKED) {
		// Straight ahead on the ground plane. The pitch of the camera does not lift the motion.
		forward = Vector3(0, 0, in_direction.y).rotated(Vector3(0, 1, 0), viewport->camera->get_rotation().y);
	} else {
		forward = camera_transform.basis.xform(Vector3(0, 0, in_direction.y));
	}
	const Vector3 right = camera_transform.basis.xform(Vector3(in_direction.x, 0, 0));
	const Vector3 motion = (forward + right) * in_speed;

	View3DController::Cursor &cursor = viewport->view_3d_controller->cursor;
	cursor.pos_x += motion.x;
	cursor.pos_y += motion.y;
	cursor.pos_z += motion.z;
	cursor.eye_pos_x += motion.x;
	cursor.eye_pos_y += motion.y;
	cursor.eye_pos_z += motion.z;
}

void ViewportNavigationControl::_update_navigation() {
	if (focused_index == -1) {
		return;
	}

	const Ref<View3DController> &controller = viewport->view_3d_controller;
	const Vector2 stick = focused_pos - get_size() / 2.0;
	const Vector2 direction = stick.normalized();
	const real_t factor = EntityNavigationRules::get_stick_speed_factor(nav_mode, stick.length(), get_size().x);
	const real_t speed = controller->get_freelook_speed() * factor;

	switch (nav_mode) {
		case View3DController::NAV_MODE_MOVE:
			_move_cursor(direction, speed);
			break;
		case View3DController::NAV_MODE_LOOK:
			controller->cursor_look(nullptr, direction * speed);
			break;
		case View3DController::NAV_MODE_PAN:
			controller->cursor_pan(nullptr, -direction * speed);
			break;
		case View3DController::NAV_MODE_ZOOM:
			controller->cursor_zoom(nullptr, direction * speed);
			break;
		case View3DController::NAV_MODE_ORBIT:
			controller->cursor_orbit(nullptr, direction * speed);
			break;
		case View3DController::NAV_MODE_NONE:
			break;
	}
}

void ViewportNavigationControl::set_navigation_mode(View3DController::NavigationMode in_nav_mode) {
	nav_mode = in_nav_mode;
}

void ViewportNavigationControl::set_viewport(Entity3DEditorViewport *in_viewport) {
	viewport = in_viewport;
}

void ViewportRotationControl::_refresh_axis_data() {
	axis_menu_options.clear();
	const int views_by_axis[] = {
		Entity3DEditorViewport::VIEW_RIGHT,
		Entity3DEditorViewport::VIEW_TOP,
		Entity3DEditorViewport::VIEW_FRONT,
		Entity3DEditorViewport::VIEW_LEFT,
		Entity3DEditorViewport::VIEW_BOTTOM,
		Entity3DEditorViewport::VIEW_REAR,
	};
	for (const int view : views_by_axis) {
		axis_menu_options.push_back(view);
	}

	axis_colors.clear();
	axis_colors.push_back(get_theme_color(CACHED_NAME("axis_x_color"), EditorStringName(Editor)));
	axis_colors.push_back(get_theme_color(CACHED_NAME("axis_y_color"), EditorStringName(Editor)));
	axis_colors.push_back(get_theme_color(CACHED_NAME("axis_z_color"), EditorStringName(Editor)));
}

void ViewportRotationControl::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE:
			_refresh_axis_data();
			queue_redraw();
			break;
		case NOTIFICATION_DRAW:
			if (viewport != nullptr) {
				_draw();
			}
			break;
		case NOTIFICATION_MOUSE_EXIT:
			focused_axis = -2;
			queue_redraw();
			break;
		case NOTIFICATION_WM_WINDOW_FOCUS_OUT:
			gizmo_activated = false;
			break;
	}
}

Vector<ViewportRotationControl::Axis2D> ViewportRotationControl::_get_sorted_axis() const {
	const real_t radius = get_size().x / 2.0 - AXIS_CIRCLE_RADIUS - 2.0 * EDSCALE;
	const Basis camera_basis = viewport->view_3d_controller->to_camera_transform().get_basis().inverse();
	return EntityNavigationRules::get_axis_points(camera_basis, get_size() / 2.0, radius);
}

void ViewportRotationControl::_draw() {
	if (focused_axis > -2 || orbiting_index != -1) {
		draw_circle(get_size() / 2.0, get_size().x / 2.0, Color(0.5, 0.5, 0.5, 0.25), true, -1.0, true);
	}

	for (const Axis2D &axis : _get_sorted_axis()) {
		_draw_axis(axis);
	}
}

void ViewportRotationControl::_draw_axis(const Axis2D &in_axis) {
	const bool focused = focused_axis == in_axis.axis;
	const Color base = axis_colors[in_axis.axis % 3];
	const EntityNavigationRules::AxisPalette palette = EntityNavigationRules::get_axis_palette(base, focused, in_axis.is_positive, in_axis.z_axis);

	if (in_axis.is_positive) {
		_draw_positive_axis(in_axis, palette);
	} else {
		_draw_negative_axis(in_axis, palette);
	}
}

void ViewportRotationControl::_draw_positive_axis(const Axis2D &in_axis, const EntityNavigationRules::AxisPalette &in_palette) {
	const Vector2 center = get_size() / 2.0;
	const Vector2 spoke = in_axis.screen_point - center;
	const float spoke_length = MAX(spoke.length() - AXIS_CIRCLE_RADIUS - 0.5 * EDSCALE, 0);

	draw_line(center + spoke.limit_length(0.5 * EDSCALE), center + spoke.limit_length(spoke_length), in_palette.fill, 1.5 * EDSCALE, true);
	draw_circle(in_axis.screen_point, AXIS_CIRCLE_RADIUS, in_palette.fill, true, -1.0, true);

	const String letter = EntityNavigationRules::get_axis_label(in_axis.axis, true);
	const Ref<Font> font = get_theme_font(CACHED_NAME("rotation_control"), EditorStringName(EditorFonts));
	const int font_size = get_theme_font_size(CACHED_NAME("rotation_control_size"), EditorStringName(EditorFonts));
	const Size2 letter_size = font->get_char_size(letter[0], font_size);
	const Vector2 letter_offset(-letter_size.width / 2.0, letter_size.height * 0.25);
	draw_char(font, in_axis.screen_point + letter_offset, letter, font_size, in_palette.label);
}

void ViewportRotationControl::_draw_negative_axis(const Axis2D &in_axis, const EntityNavigationRules::AxisPalette &in_palette) {
	draw_circle(in_axis.screen_point, AXIS_CIRCLE_RADIUS, in_palette.fill, true, -1.0, true);
	draw_circle(in_axis.screen_point, AXIS_CIRCLE_RADIUS * 0.8, in_palette.fill.darkened(0.4), true, -1.0, true);

	const String text = EntityNavigationRules::get_axis_label(in_axis.axis, false);
	const Ref<Font> font = get_theme_font(CACHED_NAME("rotation_control"), EditorStringName(EditorFonts));
	const int font_size = get_theme_font_size(CACHED_NAME("rotation_control_size"), EditorStringName(EditorFonts));
	const Size2 text_size = font->get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1.0f, font_size);
	const float text_height = font->get_ascent(font_size) + font->get_descent(font_size);
	const Vector2 text_offset(-text_size.width / 2.0, text_height * 0.25);
	draw_string(font, in_axis.screen_point + text_offset, text, HORIZONTAL_ALIGNMENT_LEFT, -1.0f, font_size, in_palette.label);
}

void ViewportRotationControl::_process_click(int in_index, Vector2 in_position, bool in_pressed) {
	if (orbiting_index != -1 && orbiting_index != in_index) {
		return;
	}

	if (in_pressed) {
		if (is_inside_circle(in_position, get_size())) {
			orbiting_index = in_index;
		}
		return;
	}

	// Letting go over an axis end turns the view to look along that axis.
	if (focused_axis > -1 && gizmo_activated) {
		viewport->_menu_option(axis_menu_options[focused_axis]);
		_update_focus();
	}
	orbiting_index = -1;
	release_captured_mouse(orbiting_mouse_start);
}

void ViewportRotationControl::_process_drag(Ref<InputEventWithModifiers> in_event, int in_index, Vector2 in_position, Vector2 in_relative_position) {
	const bool moved_enough = original_mouse_pos.distance_to(get_local_mouse_position()) > 4 * EDSCALE;
	if (!(orbiting_index == in_index && gizmo_activated && moved_enough)) {
		_update_focus();
		return;
	}

	if (capture_mouse_for_drag()) {
		orbiting_mouse_start = in_position;
		saved_cursor = viewport->view_3d_controller->cursor;
	}
	viewport->view_3d_controller->cursor_orbit(in_event, in_relative_position);
	focused_axis = -1;
}

void ViewportRotationControl::_cancel_orbit() {
	if (release_captured_mouse(orbiting_mouse_start)) {
		viewport->view_3d_controller->cursor = saved_cursor;
		gizmo_activated = false;
	}
}

void ViewportRotationControl::_handle_button(const Ref<InputEventMouseButton> &in_button) {
	if (in_button->get_button_index() == MouseButton::RIGHT) {
		_cancel_orbit();
		return;
	}
	if (in_button->get_button_index() != MouseButton::LEFT) {
		return;
	}

	_process_click(MOUSE_POINTER_ID, in_button->get_position(), in_button->is_pressed());
	if (in_button->is_pressed()) {
		gizmo_activated = true;
		original_mouse_pos = get_local_mouse_position();
		grab_focus();
	}
}

void ViewportRotationControl::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	const Ref<InputEventKey> key = in_event;
	if (key.is_valid() && key->is_action_pressed(CACHED_NAME("ui_cancel"), false, true)) {
		_cancel_orbit();
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		_handle_button(button);
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		const Vector2 relative = viewport->view_3d_controller->get_warped_mouse_motion(motion, viewport->surface->get_global_rect());
		_process_drag(motion, MOUSE_POINTER_ID, motion->get_global_position(), relative);
	}

	const Ref<InputEventScreenTouch> touch = in_event;
	if (touch.is_valid()) {
		_process_click(touch->get_index(), touch->get_position(), touch->is_pressed());
	}

	const Ref<InputEventScreenDrag> drag = in_event;
	if (drag.is_valid()) {
		_process_drag(nullptr, drag->get_index(), drag->get_position(), drag->get_relative());
	}
}

void ViewportRotationControl::_update_focus() {
	const int previous_focus = focused_axis;
	const Vector2 mouse_pos = get_local_mouse_position();

	focused_axis = is_inside_circle(mouse_pos, get_size()) ? -1 : -2;
	// Axis ends sit on top of each other when the camera looks along an axis. The last one in draw order wins.
	for (const Axis2D &axis : _get_sorted_axis()) {
		if (mouse_pos.distance_to(axis.screen_point) < AXIS_CIRCLE_RADIUS) {
			focused_axis = axis.axis;
		}
	}

	if (focused_axis != previous_focus) {
		queue_redraw();
	}
}

void ViewportRotationControl::set_viewport(Entity3DEditorViewport *in_viewport) {
	viewport = in_viewport;
}

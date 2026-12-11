/**************************************************************************/
/*  entity_spatial_editor_viewport.cpp                                         */

#include "editor/scene/spatial/entity_spatial_editor_viewport.h"

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "editor/scene/spatial/composition_guides.h"
#include "editor/scene/spatial/entity_spatial_editor_constants.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/ui/label.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/subviewport_container.h"
#include "systems/rendering/rendering_system.h"

using namespace Entity3DEditorConstants;

Entity3DEditorSelectedItem::~Entity3DEditorSelectedItem() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	for (const RID *box : { &sbox_instance, &sbox_instance_offset, &sbox_instance_xray, &sbox_instance_xray_offset }) {
		if (box->is_valid()) {
			RenderingSystem::get_singleton()->free_rid(*box);
		}
	}
}

void Entity3DEditorViewport::_update_navigation_controls_visibility() {
	// The controls move the editor camera, so they have no use while a scene camera shows the view.
	const bool editor_camera_in_use = !previewing_cinema && !previewing_camera;
	rotation_control->set_visible(editor_camera_in_use && GET_EDITOR_SETTING("editors/spatial/navigation/show_viewport_rotation_gizmo"));

	const bool show_navigation = editor_camera_in_use && GET_EDITOR_SETTING("editors/spatial/navigation/show_viewport_navigation_gizmo");
	position_control->set_visible(show_navigation);
	look_control->set_visible(show_navigation);
}

bool Entity3DEditorViewport::_is_rotation_arc_visible() const {
	return _edit.mode == TRANSFORM_ROTATE && !Math::is_zero_approx(_edit.accumulated_rotation_angle) && _edit.gizmo_initiated;
}

void Entity3DEditorViewport::_update_shrink() {
	const float scaling_3d_scale = GET_PROJECT_SETTING("rendering/scaling_spatial/scale");
	const float shrink_factor = _is_view_item_checked(VIEW_HALF_RESOLUTION) ? 0.5 : 1.0;
	viewport->set_scaling_3d_scale(MAX(0.25, scaling_3d_scale * shrink_factor));
}

float Entity3DEditorViewport::get_znear() const {
	return CLAMP(spatial_editor->get_znear(), MIN_Z, MAX_Z);
}

float Entity3DEditorViewport::get_zfar() const {
	return CLAMP(spatial_editor->get_zfar(), MIN_Z, MAX_Z);
}

float Entity3DEditorViewport::get_fov() const {
	return CLAMP(spatial_editor->get_fov() * view_3d_controller->cursor.fov_scale, MIN_FOV, MAX_FOV);
}

Transform3D Entity3DEditorViewport::_get_camera_transform() const {
	return camera->get_global_transform();
}

Vector3 Entity3DEditorViewport::_get_camera_position() const {
	return _get_camera_transform().origin;
}

Point2 Entity3DEditorViewport::point_to_screen(const Vector3 &in_point) {
	return camera->unproject_position(in_point);
}

Vector3 Entity3DEditorViewport::get_ray_pos(const Vector2 &in_pos_arg) const {
	return camera->project_ray_origin(in_pos_arg);
}

Vector3 Entity3DEditorViewport::_get_camera_normal() const {
	return -_get_camera_transform().basis.get_column(2);
}

Vector3 Entity3DEditorViewport::get_ray(const Vector2 &in_pos_arg) const {
	return camera->project_ray_normal(in_pos_arg);
}

void Entity3DEditorViewport::_view_state_changed() {
	switch (view_3d_controller->get_orthogonal_mode()) {
		case View3DController::ORTHOGONAL_AUTO:
			_menu_option(VIEW_ORTHOGONAL);
			view_3d_controller->force_auto_orthogonal();
			break;
		case View3DController::ORTHOGONAL_DISABLED:
			_menu_option(VIEW_PERSPECTIVE);
			break;
		default:
			break;
	}
	_update_name();
}

void Entity3DEditorViewport::_update_name() {
	view_display_menu->set_text(view_3d_controller->get_view_type_name());
	view_display_menu->reset_size();
}

void Entity3DEditorViewport::_surface_mouse_enter() {
	if (Input::get_singleton()->get_mouse_mode() == Input::MouseMode::MOUSE_MODE_CAPTURED) {
		return;
	}
	if (surface->has_focus()) {
		return;
	}

	// A text field the user is typing in keeps the focus.
	const Control *focus_owner = get_viewport()->gui_get_focus_owner();
	if (!focus_owner || !focus_owner->is_text_field()) {
		surface->grab_focus();
	}
}

void Entity3DEditorViewport::_surface_mouse_exit() {
	_reset_preview_material();
	_remove_preview_material();
	_remove_preview_node();
}

void Entity3DEditorViewport::_surface_focus_enter() {
	view_display_menu->set_disable_shortcuts(false);
}

void Entity3DEditorViewport::_surface_focus_exit() {
	view_display_menu->set_disable_shortcuts(true);
}

void Entity3DEditorViewport::_cursor_distance_scaled() {
	zoom_indicator_delay = ZOOM_FREELOOK_INDICATOR_DELAY_S;
	surface->queue_redraw();
}

void Entity3DEditorViewport::_freelook_changed() {
	spatial_editor->set_freelook_viewport(view_3d_controller->is_freelook_enabled() ? this : nullptr);
}

void Entity3DEditorViewport::_freelook_speed_scaled() {
	zoom_indicator_delay = ZOOM_FREELOOK_INDICATOR_DELAY_S;
	surface->queue_redraw();
}

bool Entity3DEditorViewport::_is_nav_modifier_pressed(const String &in_name_arg) {
	return _is_shortcut_empty(in_name_arg) || Input::get_singleton()->is_action_pressed(in_name_arg);
}

bool Entity3DEditorViewport::_is_shortcut_empty(const String &in_name_arg) {
	Ref<Shortcut> check_shortcut = ED_GET_SHORTCUT(in_name_arg);

	RETURN_VALUE_IF_MSG(check_shortcut.is_null(), true, "The Shortcut was null, possible name mismatch.");

	return check_shortcut->get_events().is_empty();
}

void Entity3DEditorViewport::set_message(const String &in_message, float in_time) {
	message = in_message;
	message_time = in_time;
}

void Entity3DEditorViewport::_guides_option(int in_id_arg) {
	if (in_id_arg < CompositionGuides::GUIDE_MAX) {
		_set_guides(guide_flags ^ (1 << in_id_arg), guide_frame);
	} else {
		_set_guides(guide_flags, in_id_arg - CompositionGuides::GUIDE_MAX);
	}
}

void Entity3DEditorViewport::_set_guides(int in_flags_arg, int in_frame_arg) {
	guide_flags = in_flags_arg & ((1 << CompositionGuides::GUIDE_MAX) - 1);
	guide_frame = CLAMP(in_frame_arg, 0, CompositionGuides::FRAME_CHOICE_COUNT - 1);
	for (int i = 0; i < CompositionGuides::GUIDE_MAX; i++) {
		guides_submenu->set_item_checked(guides_submenu->get_item_index(i), guide_flags & (1 << i));
	}
	for (int i = 0; i < CompositionGuides::FRAME_CHOICE_COUNT; i++) {
		const int id = CompositionGuides::GUIDE_MAX + i;
		guides_submenu->set_item_checked(guides_submenu->get_item_index(id), i == guide_frame);
	}
	surface->queue_redraw();
}

real_t Entity3DEditorViewport::_get_guide_frame_ratio() const {
	if (guide_frame == CompositionGuides::FRAME_NONE) {
		return 0;
	}
	if (guide_frame == CompositionGuides::FRAME_PROJECT) {
		const real_t height = GET_PROJECT_SETTING("display/window/size/viewport_height");
		return height > 0 ? real_t(GET_PROJECT_SETTING("display/window/size/viewport_width")) / height : 0;
	}
	return CompositionGuides::FRAME_RATIOS[guide_frame - CompositionGuides::FRAME_FIRST_RATIO].ratio;
}

void Entity3DEditorViewport::_draw_guides() {
	const Size2 size = surface->get_size();
	const Rect2 frame = CompositionGuides::get_frame(size, _get_guide_frame_ratio());
	for (const Rect2 &area : CompositionGuides::get_mask(size, frame)) {
		surface->draw_rect(area, Color(0, 0, 0, 0.6));
	}
	const Vector<Point2> lines = CompositionGuides::get_lines(frame, guide_flags);
	for (int i = 0; i + 1 < lines.size(); i += 2) {
		// A dark line under a light one keeps the guide visible on any scene.
		surface->draw_line(lines[i], lines[i + 1], Color(0, 0, 0, 0.5), 2 * EDSCALE);
		surface->draw_line(lines[i], lines[i + 1], Color(1, 1, 1, 0.8), EDSCALE);
	}
}

void Entity3DEditorViewport::_update_centered_labels() {
	for (Label *label : { cinema_label, locked_label }) {
		if (label->is_visible()) {
			// The label grows from the middle, so the offset puts its center on the anchor.
			label->reset_size();
			label->set_anchor_and_offset(SIDE_LEFT, 0.5f, -label->get_size().width / 2.0f);
		}
	}
}

void Entity3DEditorViewport::_disable_follow_mode() {
	// Exit follow mode by resetting the number of times the follow shortcut was used consecutively.
	times_focused_consecutively = 0;
}

void Entity3DEditorViewport::_reset_follow_mode_count() {
	// The count is even once the shortcut has pressed on into following. A selection change keeps that.
	const bool following = times_focused_consecutively >= 2 && times_focused_consecutively % 2 == 0;
	if (following) {
		return;
	}
	times_focused_consecutively = 0;
}

void Entity3DEditorViewport::_selection_result_pressed(int in_result) {
	if (selection_results_menu.size() <= in_result) {
		return;
	}

	clicked = selection_results_menu[in_result]->get_instance_id();
	if (clicked.is_valid()) {
		_select_clicked(true);
	}
	selection_results_menu.clear();
}

void Entity3DEditorViewport::_selection_menu_hide() {
	selection_menu->clear();
	selection_menu->reset_size();
	selection_results.clear();
}

void Entity3DEditorViewport::_set_lock_view_rotation(bool in_lock_rotation) {
	view_3d_controller->set_lock_rotation(in_lock_rotation);
	_set_view_item_checked(VIEW_LOCK_ROTATION, in_lock_rotation);
	locked_label->set_visible(in_lock_rotation);
}

void Entity3DEditorViewport::_add_advanced_debug_draw_mode_item(const String &in_name_arg, int in_value, SupportedRenderingMethods in_rendering_methods, const String &in_tooltip) {
	display_submenu->add_radio_check_item(in_name_arg, in_value);
	Array item_data = { in_rendering_methods, in_tooltip };
	display_submenu->set_item_metadata(-1, item_data); // Tooltip is assigned in NOTIFICATION_TRANSLATION_CHANGED.
}

void Entity3DEditorViewport::set_dock_inset(Side in_side, int in_inset) {
	overlay->set_offset(SIDE_LEFT, in_side == SIDE_LEFT ? in_inset : 0);
	overlay->set_offset(SIDE_TOP, in_side == SIDE_TOP ? in_inset : 0);
	overlay->set_offset(SIDE_RIGHT, in_side == SIDE_RIGHT ? -in_inset : 0);
	overlay->set_offset(SIDE_BOTTOM, in_side == SIDE_BOTTOM ? -in_inset : 0);
}

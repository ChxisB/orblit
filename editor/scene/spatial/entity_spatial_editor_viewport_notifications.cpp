/**************************************************************************/
/*  entity_spatial_editor_viewport_notifications.cpp                      */

#include "core/config/project_settings.h"
#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/string/translation_system.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_editor_constants.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/scene/spatial/entity_spatial_viewport_metrics.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/gradient.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/ui/box_container.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/label.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/rich_text_label.h"
#include "systems/rendering/rendering_system.h"

using namespace Entity3DEditorConstants;

namespace {

void override_label_colors(Control *in_control) {
	const Ref<Theme> &editor_theme = EditorNode::get_singleton()->get_editor_theme();
	in_control->begin_bulk_theme_override();
	in_control->add_theme_color_override(SCENE_NAME(font_color), editor_theme->get_color(CACHED_NAME("font_dark_background_color"), EditorStringName(Editor)));
	in_control->add_theme_color_override("font_hover_color", editor_theme->get_color(CACHED_NAME("font_dark_background_hover_color"), EditorStringName(Editor)));
	in_control->add_theme_color_override("font_focus_color", editor_theme->get_color(CACHED_NAME("font_dark_background_focus_color"), EditorStringName(Editor)));
	in_control->add_theme_color_override("font_pressed_color", editor_theme->get_color(CACHED_NAME("font_dark_background_pressed_color"), EditorStringName(Editor)));
	in_control->add_theme_color_override("font_hover_pressed_color", editor_theme->get_color(CACHED_NAME("font_dark_background_hover_pressed_color"), EditorStringName(Editor)));
	in_control->end_bulk_theme_override();
}

void override_control_stylebox(Control *in_control, const Ref<StyleBox> &in_stylebox) {
	in_control->begin_bulk_theme_override();
	in_control->add_theme_style_override(CoreStringName(normal), in_stylebox);
	in_control->add_theme_style_override("normal_mirrored", in_stylebox);
	in_control->add_theme_style_override(SCENE_NAME(hover), in_stylebox);
	in_control->add_theme_style_override("hover_mirrored", in_stylebox);
	in_control->add_theme_style_override("hover_pressed", in_stylebox);
	in_control->add_theme_style_override("hover_pressed_mirrored", in_stylebox);
	in_control->add_theme_style_override(SCENE_NAME(pressed), in_stylebox);
	in_control->add_theme_style_override("pressed_mirrored", in_stylebox);
	in_control->add_theme_style_override("focus", in_stylebox);
	in_control->add_theme_style_override("focus_mirrored", in_stylebox);
	in_control->add_theme_style_override("disabled", in_stylebox);
	in_control->add_theme_style_override("disabled_mirrored", in_stylebox);
	in_control->end_bulk_theme_override();
}

// The gradient runs from the good colour at 0 to the bad colour at 1, so a frame time of 30 ms is the worst.
constexpr double WORST_FRAME_MS = 30.0;

} //namespace

void Entity3DEditorViewport::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_TRANSLATION_CHANGED:
			_on_translation_changed();
			break;
		case NOTIFICATION_START:
			ProjectSettings::get_singleton()->connect("settings_changed", member_callable(this, &Entity3DEditorViewport::_project_settings_changed));
			_update_navigation_controls_visibility();
			_init_gizmo_instance(index);
			break;
		case NOTIFICATION_VISIBILITY_CHANGED:
			_on_visibility_changed();
			break;
		case NOTIFICATION_RESIZED:
			member_callable(this, &Entity3DEditorViewport::update_transform_gizmo_view).call_deferred();
			break;
		case NOTIFICATION_FRAME:
			_on_frame();
			break;
		case NOTIFICATION_STEP:
			if (collision_reposition) {
				_step_collision_reposition();
			}
			_step_preview_node();
			break;
		case NOTIFICATION_APPLICATION_FOCUS_OUT:
		case NOTIFICATION_WM_WINDOW_FOCUS_OUT:
			_on_focus_out();
			break;
		case NOTIFICATION_THEME_CHANGED:
			_on_theme_changed();
			break;
		case NOTIFICATION_DRAG_END:
			// Clear preview material when dropped outside applicable object.
			if (spatial_editor->get_preview_material().is_valid() && !is_drag_successful()) {
				_reset_preview_material();
				_remove_preview_material();
			} else {
				_remove_preview_node();
			}
			break;
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED:
			_update_view_3d_controller();
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("editors/spatial")) {
				_update_navigation_controls_visibility();
			}
			break;
	}
}

void Entity3DEditorViewport::_on_translation_changed() {
	_update_name();
	_update_centered_labels();
	message_time = MIN(message_time, 0.001); // Make it disappear.

	const int item_count = display_submenu->get_item_count();
	for (int i = 0; i < item_count; i++) {
		const Array item_data = display_submenu->get_item_metadata(i);
		if (!item_data.is_empty()) {
			_refresh_display_item(i, item_data);
		}
	}
}

// A debug draw mode that the current renderer cannot show stays in the menu, greyed out with the reason.
void Entity3DEditorViewport::_refresh_display_item(int in_index, const Array &in_item_data) {
	const SupportedRenderingMethods rendering_methods = in_item_data[0];
	const String base_tooltip = in_item_data[1];
	const String renderer = OS::get_singleton()->get_current_rendering_method();

	bool disabled = false;
	String disabled_tooltip;
	switch (rendering_methods) {
		case SupportedRenderingMethods::ALL:
			break;
		case SupportedRenderingMethods::FORWARD_PLUS_MOBILE:
			disabled = renderer == "gl_compatibility";
			disabled_tooltip = TTR("This debug draw mode is only supported when using the Forward+ or Mobile renderer.");
			break;
		case SupportedRenderingMethods::FORWARD_PLUS:
			disabled = renderer == "gl_compatibility" || renderer == "mobile";
			disabled_tooltip = TTR("This debug draw mode is only supported when using the Forward+ renderer.");
			break;
	}

	display_submenu->set_item_disabled(in_index, disabled);
	String tooltip = TTR(base_tooltip);
	if (disabled) {
		tooltip = tooltip.is_empty() ? disabled_tooltip : tooltip + "\n\n" + disabled_tooltip;
	}
	display_submenu->set_item_tooltip(in_index, tooltip);
}

void Entity3DEditorViewport::_on_visibility_changed() {
	const bool vp_visible = is_visible_in_stage();
	set_frame_enabled(vp_visible);
	set_step_enabled(vp_visible);

	if (vp_visible) {
		const bool orthogonal_checked = _is_view_item_checked(VIEW_ORTHOGONAL);
		if (view_3d_controller->is_orthogonal() != orthogonal_checked) {
			view_3d_controller->set_orthogonal(orthogonal_checked);
		}
		view_3d_controller->update_camera();
		_update_name();
	} else {
		view_3d_controller->set_freelook_enabled(false);
		_pilot_commit_undo_session();
	}
	member_callable(this, &Entity3DEditorViewport::update_transform_gizmo_view).call_deferred();
}

void Entity3DEditorViewport::_on_frame() {
	if (ruler->is_inside_stage() && ruler_start_point->is_visible()) {
		_update_ruler();
	}

	const real_t delta = get_frame_delta();
	_tick_zoom_indicator(delta);
	if (view_3d_controller->is_freelook_enabled()) {
		view_3d_controller->update_freelook(delta);
		_disable_follow_mode();
	}
	_tick_follow_mode();
	_tick_cinema_preview();
	_tick_camera(delta);
	_update_selection_boxes();
	_tick_message();
	_update_info_panel();
	_update_frame_time_panel();
}

void Entity3DEditorViewport::_tick_zoom_indicator(real_t in_delta) {
	if (zoom_indicator_delay <= 0) {
		return;
	}
	zoom_indicator_delay -= in_delta;
	if (zoom_indicator_delay <= 0) {
		surface->queue_redraw();
		zoom_limit_label->hide();
	}
}

void Entity3DEditorViewport::_tick_follow_mode() {
	// Piloting moves the camera the view follows, so the view would chase its own motion. Following resumes when the preview ends.
	const bool piloting_followed = previewing && focused_node_id == previewing->get_instance_id();
	const bool following = focused_node_id.is_valid() && !piloting_followed && get_selected_count() > 0 && times_focused_consecutively >= 2 && times_focused_consecutively % 2 == 0;
	if (!following) {
		follow_mode->hide();
		return;
	}

	Entity *focused_node = ObjectRegistry::get_instance<Entity>(focused_node_id);
	if (!focused_node) {
		_disable_follow_mode();
		return;
	}
	follow_mode->set_text(vformat(TTR("Following %s"), focused_node->get_name()));
	follow_mode->set_button_icon(get_editor_theme_icon(focused_node->get_class()));
	follow_mode->show();
	if (follow_mode_uses_aabb) {
		focus_aabb();
	} else {
		focus_selection();
	}
}

void Entity3DEditorViewport::_tick_cinema_preview() {
	Entity *scene_root = StageDock::get_singleton()->get_editor_data()->get_edited_scene_root();
	if (!previewing_cinema || !scene_root) {
		return;
	}
	Camera3D *scene_camera = scene_root->get_viewport()->get_camera_3d();
	if (!scene_camera || scene_camera == previewing) {
		return;
	}

	// Switch the viewport to the camera that the scene itself uses.
	if (previewing) {
		_pilot_commit_undo_session();
		previewing->disconnect(SCENE_NAME(stage_exited), member_callable(this, &Entity3DEditorViewport::_preview_exited_scene));
		previewing->disconnect(CoreStringName(property_list_changed), member_callable(this, &Entity3DEditorViewport::_preview_camera_property_changed));
	}
	previewing = scene_camera;
	previewing->connect(SCENE_NAME(stage_exited), member_callable(this, &Entity3DEditorViewport::_preview_exited_scene));
	previewing->connect(CoreStringName(property_list_changed), member_callable(this, &Entity3DEditorViewport::_preview_camera_property_changed));
	RS::get_singleton()->viewport_attach_camera(viewport->get_viewport_rid(), scene_camera->get_camera());
	surface->queue_redraw();
}

void Entity3DEditorViewport::_tick_camera(real_t in_delta) {
	if (_camera_moved_externally()) {
		// A tool script has probably moved the camera since this plugin set it. The new transform becomes the cursor.
		pilot_undo_session_active = false;
		pilot_undo_idle_time = 0.0;
		_apply_camera_transform_to_cursor();
		view_3d_controller->update_camera();
	} else {
		view_3d_controller->update_camera(in_delta);
	}
	_pilot_tick_undo_session(in_delta);
}

void Entity3DEditorViewport::_update_selection_boxes() {
	bool changed = false;
	bool exist = false;

	for (const KeyValue<ObjectID, Object *> &entry : editor_selection->get_selection()) {
		Entity3D *spatial = ObjectRegistry::get_instance<Entity3D>(entry.key);
		if (!spatial) {
			continue;
		}
		Entity3DEditorSelectedItem *item = editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(spatial);
		if (!item) {
			continue;
		}
		const Transform3D xform = spatial->get_global_gizmo_transform();
		if (!xform.is_finite()) {
			continue;
		}

		const AABB new_aabb = _calculate_spatial_bounds(spatial);
		exist = true;
		if (item->last_xform == xform && item->aabb == new_aabb && !item->last_xform_dirty) {
			continue;
		}
		changed = true;
		item->last_xform_dirty = false;
		item->last_xform = xform;
		item->aabb = new_aabb;

		// The offset box is a little larger, so it shows around the box on a surface that lies flush with it.
		const Transform3D box = EntityViewportMetrics::fit_box_to_bounds(xform, new_aabb, Vector3(0.005, 0.005, 0.005));
		const Transform3D offset_box = EntityViewportMetrics::fit_box_to_bounds(xform, new_aabb, Vector3(0.01, 0.01, 0.01));
		RenderingSystem *rendering = RenderingSystem::get_singleton();
		rendering->instance_set_transform(item->sbox_instance, box);
		rendering->instance_set_transform(item->sbox_instance_offset, offset_box);
		rendering->instance_set_transform(item->sbox_instance_xray, box);
		rendering->instance_set_transform(item->sbox_instance_xray_offset, offset_box);
	}

	if (changed || (spatial_editor->is_gizmo_visible() && !exist)) {
		spatial_editor->update_transform_gizmo();
	}
}

void Entity3DEditorViewport::_tick_message() {
	if (message_time <= 0) {
		return;
	}
	if (message != last_message) {
		surface->queue_redraw();
		last_message = message;
	}
	message_time -= get_frame_delta();
	if (message_time < 0) {
		surface->queue_redraw();
	}
}

void Entity3DEditorViewport::_update_info_panel() {
	const bool show_info = _is_view_item_checked(VIEW_INFORMATION);
	if (show_info != info_panel->is_visible()) {
		info_panel->set_visible(show_info);
	}
	if (show_info) {
		info_label->set_text(_build_info_text(previewing ? *previewing : *camera));
	}
}

String Entity3DEditorViewport::_build_info_text(const Camera3D &in_camera) const {
	const real_t scale = viewport->get_scaling_3d_scale();
	const Vector3 position = in_camera.get_position();
	const String viewport_size = vformat(U"%d × %d", viewport->get_size().x * scale, viewport->get_size().y * scale);

	String text;
	text += vformat(TTR("X: %s"), rtos(position.x).pad_decimals(1)) + "\n";
	text += vformat(TTR("Y: %s"), rtos(position.y).pad_decimals(1)) + "\n";
	text += vformat(TTR("Z: %s"), rtos(position.z).pad_decimals(1)) + "\n";
	text += "\n";
	text += vformat(
			TTR("Size: %s (%.1fMP)") + "\n",
			viewport_size,
			viewport->get_size().x * viewport->get_size().y * Math::pow(scale, 2) * 0.000001);

	text += "\n";
	text += vformat(TTR("Objects: %d"), viewport->get_render_info(Viewport::RENDER_INFO_TYPE_VISIBLE, Viewport::RENDER_INFO_OBJECTS_IN_FRAME)) + "\n";
	text += vformat(TTR("Primitives: %d"), viewport->get_render_info(Viewport::RENDER_INFO_TYPE_VISIBLE, Viewport::RENDER_INFO_PRIMITIVES_IN_FRAME)) + "\n";
	text += vformat(TTR("Draw Calls: %d"), viewport->get_render_info(Viewport::RENDER_INFO_TYPE_VISIBLE, Viewport::RENDER_INFO_DRAW_CALLS_IN_FRAME));
	return text;
}

void Entity3DEditorViewport::_update_frame_time_panel() {
	const bool show_fps = _is_view_item_checked(VIEW_FRAME_TIME);
	const RID viewport_rid = viewport->get_viewport_rid();

	if (show_fps != frame_time_panel->is_visible()) {
		frame_time_panel->set_visible(show_fps);
		RS::get_singleton()->viewport_set_measure_render_time(viewport_rid, show_fps);
		EntityViewportMetrics::fill_frame_history(cpu_time_history, FRAME_TIME_HISTORY);
		EntityViewportMetrics::fill_frame_history(gpu_time_history, FRAME_TIME_HISTORY);
		cpu_time_history_index = 0;
		gpu_time_history_index = 0;
	}
	if (!show_fps) {
		return;
	}

	// A floor keeps unrealistically low values out. For the GPU it also stops the division by zero, which limits the FPS to 100000.
	const double cpu_time = MAX(0.01, EntityViewportMetrics::push_frame_sample(cpu_time_history, cpu_time_history_index, FRAME_TIME_HISTORY, RS::get_singleton()->viewport_get_measured_render_time_cpu(viewport_rid)));
	const double gpu_time = MAX(0.01, EntityViewportMetrics::push_frame_sample(gpu_time_history, gpu_time_history_index, FRAME_TIME_HISTORY, RS::get_singleton()->viewport_get_measured_render_time_gpu(viewport_rid)));
	const double fps = 1000.0 / gpu_time;

	// Colours go from good to bad around the middle point at 15 ms, or 60 FPS.
	_set_timing_label(cpu_time_label, vformat(TTR("CPU Time: %s ms"), rtos(cpu_time).pad_decimals(2)), Math::remap(cpu_time, 0, WORST_FRAME_MS, 0, 1));
	_set_timing_label(gpu_time_label, vformat(TTR("GPU Time: %s ms"), rtos(gpu_time).pad_decimals(2)), Math::remap(gpu_time, 0, WORST_FRAME_MS, 0, 1));
	_set_timing_label(fps_label, vformat(TTR("FPS: %d"), fps), Math::remap(fps, 110, 10, 0, 1));
}

void Entity3DEditorViewport::_set_timing_label(Label *in_label, const String &in_text, double in_gradient_offset) {
	in_label->set_text(in_text);
	in_label->add_theme_color_override(SCENE_NAME(font_color), frame_time_gradient->get_color_at_offset(in_gradient_offset));
}

void Entity3DEditorViewport::_on_focus_out() {
	view_3d_controller->set_freelook_enabled(false);
	view_3d_controller->cursor.region_select = false;
	surface->queue_redraw();

	// A drag that is still going on is committed when the window loses the focus.
	if (_edit.mode != TRANSFORM_NONE) {
		commit_transform();
		return;
	}

	if (_edit.gizmo.is_valid()) {
		// Certain gizmo plugins should be able to commit handles without dragging them.
		if (_edit.original_mouse_pos != _edit.mouse_pos || _edit.gizmo->get_plugin()->can_commit_handle_on_click()) {
			_edit.gizmo->commit_handle(_edit.gizmo_handle, _edit.gizmo_handle_secondary, _edit.gizmo_initial_value, false);
		}
		spatial_editor->get_single_selected_node()->update_gizmos();
		_edit.gizmo = Ref<EditorEntity3DGizmo>();
		set_message("");
	}
}

void Entity3DEditorViewport::_on_theme_changed() {
	_update_centered_labels();

	view_display_menu->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiTabMenuHlDarkBackground")));
	preview_camera->set_button_icon(get_editor_theme_icon(CACHED_NAME("Camera3DDarkBackground")));
	pilot_camera->set_button_icon(get_editor_theme_icon(CACHED_NAME("3D")));

	const Ref<StyleBox> &information_stylebox = EditorNode::get_singleton()->get_gui_base()->get_theme_stylebox(CACHED_NAME("Information3dViewport"), EditorStringName(EditorStyles));
	for (Control *control : std::initializer_list<Control *>{ view_display_menu, translation_preview_button, follow_mode, preview_camera, pilot_camera, cinema_label, locked_label }) {
		override_control_stylebox(control, information_stylebox);
		override_label_colors(control);
	}
	override_label_colors(info_label);
	info_panel->add_theme_style_override(SCENE_NAME(panel), information_stylebox);
	tooltip_panel->add_theme_style_override(CoreStringName(normal), information_stylebox);
	frame_time_panel->add_theme_style_override(SCENE_NAME(panel), information_stylebox);

	frame_time_gradient->set_color(0, get_theme_color(CACHED_NAME("success_color_dark_background"), EditorStringName(Editor)));
	frame_time_gradient->set_color(1, get_theme_color(CACHED_NAME("warning_color_dark_background"), EditorStringName(Editor)));
	frame_time_gradient->set_color(2, get_theme_color(CACHED_NAME("error_color_dark_background"), EditorStringName(Editor)));

	// The panel has a minimum width so it does not change size while the numbers change quickly.
	// The width is that of a GPU time of 999.99 ms in the language of the editor.
	const float min_width = get_theme_font(CACHED_NAME("main"), EditorStringName(EditorFonts))->get_string_size(vformat(TTR("GPU Time: %s ms"), 999.99)).x;
	frame_time_panel->set_custom_minimum_size(Size2(min_width, 0) * EDSCALE);
	frame_time_vbox->add_theme_constant_override("separation", Math::round(-1 * EDSCALE));

	_style_ruler_labels();
}

void Entity3DEditorViewport::_project_settings_changed() {
	// The project window frame follows the project size.
	surface->queue_redraw();

	// Update shadow atlas if changed.
	viewport->set_positional_shadow_atlas_size(GET_PROJECT_SETTING("rendering/lights_and_shadows/positional_shadow/atlas_size"));
	viewport->set_positional_shadow_atlas_16_bits(GET_PROJECT_SETTING("rendering/lights_and_shadows/positional_shadow/atlas_16_bits"));
	static const char *const QUADRANT_SETTINGS[4] = {
		"rendering/lights_and_shadows/positional_shadow/atlas_quadrant_0_subdiv",
		"rendering/lights_and_shadows/positional_shadow/atlas_quadrant_1_subdiv",
		"rendering/lights_and_shadows/positional_shadow/atlas_quadrant_2_subdiv",
		"rendering/lights_and_shadows/positional_shadow/atlas_quadrant_3_subdiv",
	};
	for (int quadrant = 0; quadrant < 4; quadrant++) {
		const int subdiv = GET_PROJECT_SETTING(QUADRANT_SETTINGS[quadrant]);
		viewport->set_positional_shadow_atlas_quadrant_subdiv(quadrant, Viewport::PositionalShadowAtlasQuadrantSubdiv(subdiv));
	}

	// Update MSAA, screen-space AA and debanding if changed.
	viewport->set_msaa_3d(Viewport::MSAA(int(GET_PROJECT_SETTING("rendering/anti_aliasing/quality/msaa_spatial"))));
	viewport->set_screen_space_aa(Viewport::ScreenSpaceAA(int(GET_PROJECT_SETTING("rendering/anti_aliasing/quality/screen_space_aa"))));
	viewport->set_use_taa(GET_PROJECT_SETTING("rendering/anti_aliasing/quality/use_taa"));
	viewport->set_transparent_background(GET_PROJECT_SETTING("rendering/viewport/transparent_background"));
	viewport->set_use_debanding(GET_PROJECT_SETTING("rendering/anti_aliasing/quality/use_debanding"));
	viewport->set_use_occlusion_culling(GET_PROJECT_SETTING("rendering/occlusion_culling/use_occlusion_culling"));
	viewport->set_mesh_lod_threshold(float(GET_PROJECT_SETTING("rendering/mesh_lod/lod_change/threshold_pixels")));
	viewport->set_scaling_3d_mode(Viewport::Scaling3DMode(int(GET_PROJECT_SETTING("rendering/scaling_spatial/mode"))));

	// The shrink depends on the scaling mode that was just set.
	_update_shrink();

	viewport->set_fsr_sharpness(float(GET_PROJECT_SETTING("rendering/scaling_spatial/fsr_sharpness")));
	viewport->set_texture_mipmap_bias(float(GET_PROJECT_SETTING("rendering/textures/default_filters/texture_mipmap_bias")));
	viewport->set_anisotropic_filtering_level(Viewport::AnisotropicFiltering(int(GET_PROJECT_SETTING("rendering/textures/default_filters/anisotropic_filtering_level"))));
}

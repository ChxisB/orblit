/**************************************************************************/
/*  game_view_session_setup.cpp                                           */

#include "game_view_session_setup.h"

#include "core/debugger/debugger_marshalls.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"

// A game process has no editor settings, so every one it reads is listed here.
static const char *const GAME_VIEW_FLAT_SETTINGS[] = {
	"debugger/max_node_selection",
	"editors/planar/selection_rectangle_color",
	"editors/planar/locked_selection_rectangle_color",
	"editors/panning/planar_editor_panning_scheme",
	"editors/panning/simple_panning",
	"editors/panning/warped_mouse_panning",
	"editors/panning/planar_editor_pan_speed",
	"editors/polygon_editor/point_grab_radius",
};
static const char *const GAME_VIEW_FLAT_SHORTCUTS[] = {
	"canvas_item_editor/pan_view",
	"canvas_item_editor/cancel_transform",
};
#ifndef SPATIAL_DISABLED
static const char *const GAME_VIEW_SPATIAL_SETTINGS[] = {
	"editors/spatial/default_fov",
	"editors/spatial/default_z_near",
	"editors/spatial/default_z_far",
	"editors/spatial/navigation/invert_x_axis",
	"editors/spatial/navigation/invert_y_axis",
	"editors/spatial/navigation/warped_mouse_panning",
	"editors/spatial/navigation/pan_mouse_button",
	"editors/spatial/freelook/freelook_activation_modifier",
	"editors/spatial/freelook/freelook_navigation_scheme",
	"editors/spatial/freelook/freelook_base_speed",
	"editors/spatial/freelook/freelook_sensitivity",
	"editors/spatial/freelook/freelook_inertia",
	"editors/spatial/freelook/freelook_speed_zoom_link",
	"editors/spatial/freelook/freelook_invert_y_axis",
	"editors/spatial/navigation/orbit_mouse_button",
	"editors/spatial/navigation_feel/orbit_sensitivity",
	"editors/spatial/navigation_feel/orbit_inertia",
	"editors/spatial/navigation/zoom_style",
	"editors/spatial/navigation_feel/zoom_inertia",
	"editors/spatial/navigation/zoom_mouse_button",
	"editors/spatial/navigation_feel/translation_sensitivity",
	"editors/spatial/navigation_feel/translation_inertia",
	"editors/spatial/navigation_feel/angle_snap_threshold",
	"editors/spatial/navigation/emulate_3_button_mouse",
	"editors/spatial/navigation/emulate_numpad",
	"editors/spatial/selection_box_color",
};
static const char *const GAME_VIEW_SPATIAL_SHORTCUTS[] = {
	"spatial_editor/decrease_fov",
	"spatial_editor/increase_fov",
	"spatial_editor/reset_fov",
	"spatial_editor/viewport_pan_modifier_1",
	"spatial_editor/viewport_pan_modifier_2",
	"spatial_editor/viewport_orbit_modifier_1",
	"spatial_editor/viewport_orbit_modifier_2",
	"spatial_editor/viewport_orbit_snap_modifier_1",
	"spatial_editor/viewport_orbit_snap_modifier_2",
	"spatial_editor/viewport_zoom_modifier_1",
	"spatial_editor/viewport_zoom_modifier_2",
	"spatial_editor/freelook_forward",
	"spatial_editor/freelook_backwards",
	"spatial_editor/freelook_left",
	"spatial_editor/freelook_right",
	"spatial_editor/freelook_up",
	"spatial_editor/freelook_down",
	"spatial_editor/freelook_toggle",
	"spatial_editor/freelook_speed_modifier",
	"spatial_editor/freelook_slow_modifier",
};
#endif // SPATIAL_DISABLED

static const char *const GAME_VIEW_EMBEDDED_SHORTCUTS[] = {
	"editor/suspend_resume_embedded_project",
	"editor/next_frame_embedded_project",
	"canvas_item_editor/select_mode",
	"canvas_item_editor/pan_mode",
};
// Moving things needs the debugger protocol, which native builds lack.
static const char *const GAME_VIEW_EDITING_SHORTCUTS[] = {
	"canvas_item_editor/move_mode",
	"canvas_item_editor/rotate_mode",
	"canvas_item_editor/scale_mode",
	"ui_undo",
	"ui_redo",
};

template <size_t N>
static void game_view_add_settings(Dictionary &r_into, const char *const (&in_names)[N]) {
	for (const char *name : in_names) {
		r_into[name] = GET_EDITOR_SETTING(name);
	}
}

template <size_t N>
static void game_view_add_shortcuts(Dictionary &r_into, const char *const (&in_names)[N]) {
	for (const char *name : in_names) {
		r_into[name] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT(name));
	}
}

static Color game_view_theme_color(const char *in_name) {
	return EditorNode::get_singleton()->get_editor_theme()->get_color(StringName(in_name), EditorStringName(Editor));
}

Dictionary GameViewSessionSetup::runtime_select_settings(bool in_native) {
	Dictionary settings;
	game_view_add_settings(settings, GAME_VIEW_FLAT_SETTINGS);
	game_view_add_shortcuts(settings, GAME_VIEW_FLAT_SHORTCUTS);
	settings["box_selection_fill_color"] = game_view_theme_color("box_selection_fill_color");
	settings["box_selection_stroke_color"] = game_view_theme_color("box_selection_stroke_color");
	if (!in_native) {
		settings["accent_color"] = game_view_theme_color("accent_color");
		settings["axis_x_color"] = game_view_theme_color("axis_x_color");
		settings["axis_y_color"] = game_view_theme_color("axis_y_color");
	}
#ifndef SPATIAL_DISABLED
	game_view_add_settings(settings, GAME_VIEW_SPATIAL_SETTINGS);
	game_view_add_shortcuts(settings, GAME_VIEW_SPATIAL_SHORTCUTS);
#endif // SPATIAL_DISABLED
	return settings;
}

Dictionary GameViewSessionSetup::embedded_shortcuts(bool in_native) {
	Dictionary shortcuts;
	game_view_add_shortcuts(shortcuts, GAME_VIEW_EMBEDDED_SHORTCUTS);
	if (!in_native) {
		game_view_add_shortcuts(shortcuts, GAME_VIEW_EDITING_SHORTCUTS);
	}
	return shortcuts;
}

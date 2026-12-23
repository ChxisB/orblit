/**************************************************************************/
/*  entity_spatial_editor_viewport_controller.cpp                         */

#include "core/input/input_map.h"
#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "core/string/translation_system.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/settings/editor_settings.h"

namespace {

View3DController::NavigationMouseButton get_button_setting(const char *in_key) {
	return static_cast<View3DController::NavigationMouseButton>(GET_EDITOR_SETTING(in_key).operator int());
}

struct ControllerShortcut {
	View3DController::ShortcutName slot;
	const char *name;
};

struct ViewportShortcut {
	const char *path;
	const char *label;
	Key key;
	bool physical;
};

} //namespace

void Entity3DEditorViewport::_update_view_3d_controller(bool in_update_all) {
	static const ControllerShortcut SHORTCUTS[] = {
		{ View3DController::SHORTCUT_FOV_DECREASE, "spatial_editor/decrease_fov" },
		{ View3DController::SHORTCUT_FOV_INCREASE, "spatial_editor/increase_fov" },
		{ View3DController::SHORTCUT_FOV_RESET, "spatial_editor/reset_fov" },
		{ View3DController::SHORTCUT_PAN_MOD_1, "spatial_editor/viewport_pan_modifier_1" },
		{ View3DController::SHORTCUT_PAN_MOD_2, "spatial_editor/viewport_pan_modifier_2" },
		{ View3DController::SHORTCUT_ORBIT_MOD_1, "spatial_editor/viewport_orbit_modifier_1" },
		{ View3DController::SHORTCUT_ORBIT_MOD_2, "spatial_editor/viewport_orbit_modifier_2" },
		{ View3DController::SHORTCUT_ORBIT_SNAP_MOD_1, "spatial_editor/viewport_orbit_snap_modifier_1" },
		{ View3DController::SHORTCUT_ORBIT_SNAP_MOD_2, "spatial_editor/viewport_orbit_snap_modifier_2" },
		{ View3DController::SHORTCUT_FREELOOK_FORWARD, "spatial_editor/freelook_forward" },
		{ View3DController::SHORTCUT_FREELOOK_BACKWARDS, "spatial_editor/freelook_backwards" },
		{ View3DController::SHORTCUT_FREELOOK_LEFT, "spatial_editor/freelook_left" },
		{ View3DController::SHORTCUT_FREELOOK_RIGHT, "spatial_editor/freelook_right" },
		{ View3DController::SHORTCUT_FREELOOK_UP, "spatial_editor/freelook_up" },
		{ View3DController::SHORTCUT_FREELOOK_DOWN, "spatial_editor/freelook_down" },
		{ View3DController::SHORTCUT_FREELOOK_SPEED_MOD, "spatial_editor/freelook_speed_modifier" },
		{ View3DController::SHORTCUT_FREELOOK_SLOW_MOD, "spatial_editor/freelook_slow_modifier" },
		{ View3DController::SHORTCUT_ZOOM_MOD_1, "spatial_editor/viewport_zoom_modifier_1" },
		{ View3DController::SHORTCUT_ZOOM_MOD_2, "spatial_editor/viewport_zoom_modifier_2" },
	};
	for (const ControllerShortcut &entry : SHORTCUTS) {
		view_3d_controller->set_shortcut(entry.slot, ED_GET_SHORTCUT(entry.name));
	}

	if (in_update_all || EditorSettings::get_singleton()->check_changed_settings_in_group("editors/spatial")) {
		_load_navigation_settings();
		_load_freelook_settings();
	}
}

void Entity3DEditorViewport::_load_navigation_settings() {
	View3DController *controller = view_3d_controller.ptr();
	controller->set_pan_mouse_button(get_button_setting("editors/spatial/navigation/pan_mouse_button"));
	controller->set_orbit_mouse_button(get_button_setting("editors/spatial/navigation/orbit_mouse_button"));
	controller->set_zoom_mouse_button(get_button_setting("editors/spatial/navigation/zoom_mouse_button"));
	controller->set_warped_mouse_panning(get_button_setting("editors/spatial/navigation/warped_mouse_panning"));
	controller->set_zoom_style(static_cast<View3DController::ZoomStyle>(GET_EDITOR_SETTING("editors/spatial/navigation/zoom_style").operator int()));

	controller->set_orbit_sensitivity(GET_EDITOR_SETTING("editors/spatial/navigation_feel/orbit_sensitivity"));
	controller->set_orbit_inertia(GET_EDITOR_SETTING("editors/spatial/navigation_feel/orbit_inertia"));
	controller->set_zoom_inertia(GET_EDITOR_SETTING("editors/spatial/navigation_feel/zoom_inertia"));
	controller->set_translation_sensitivity(GET_EDITOR_SETTING("editors/spatial/navigation_feel/translation_sensitivity"));
	controller->set_translation_inertia(GET_EDITOR_SETTING("editors/spatial/navigation_feel/translation_inertia"));
	controller->set_angle_snap_threshold(GET_EDITOR_SETTING("editors/spatial/navigation_feel/angle_snap_threshold"));

	controller->set_emulate_3_button_mouse(GET_EDITOR_SETTING("editors/spatial/navigation/emulate_3_button_mouse"));
	controller->set_emulate_numpad(GET_EDITOR_SETTING("editors/spatial/navigation/emulate_numpad"));
	controller->set_invert_x_axis(GET_EDITOR_SETTING("editors/spatial/navigation/invert_x_axis"));
	controller->set_invert_y_axis(GET_EDITOR_SETTING("editors/spatial/navigation/invert_y_axis"));
}

void Entity3DEditorViewport::_load_freelook_settings() {
	View3DController *controller = view_3d_controller.ptr();
	controller->set_freelook_scheme(static_cast<View3DController::FreelookScheme>(GET_EDITOR_SETTING("editors/spatial/freelook/freelook_navigation_scheme").operator int()));
	controller->set_freelook_base_speed(GET_EDITOR_SETTING("editors/spatial/freelook/freelook_base_speed"));
	controller->set_freelook_sensitivity(GET_EDITOR_SETTING("editors/spatial/freelook/freelook_sensitivity"));
	controller->set_freelook_inertia(GET_EDITOR_SETTING("editors/spatial/freelook/freelook_inertia"));
	controller->set_freelook_speed_zoom_link(GET_EDITOR_SETTING("editors/spatial/freelook/freelook_speed_zoom_link"));
	controller->set_freelook_invert_y_axis(GET_EDITOR_SETTING("editors/spatial/freelook/freelook_invert_y_axis"));
}

void Entity3DEditorViewport::register_shortcut_action(const String &in_path, const String &in_name_arg, Key in_keycode, bool in_physical) {
	const Ref<Shortcut> shortcut = ED_SHORTCUT(in_path, in_name_arg, in_keycode, in_physical);
	shortcut_changed_callback(shortcut, in_path);
	// The input action follows later edits of the shortcut.
	shortcut->connect_changed(member_callable(this, &Entity3DEditorViewport::shortcut_changed_callback).bind(shortcut, in_path));
}

void Entity3DEditorViewport::shortcut_changed_callback(const Ref<Shortcut> in_shortcut, const String &in_shortcut_path) {
	InputMap *input_map = InputMap::get_singleton();
	if (input_map->has_action(in_shortcut_path)) {
		input_map->action_erase_events(in_shortcut_path);
	} else {
		input_map->add_action(in_shortcut_path);
	}
	for (const Variant &event : in_shortcut->get_events()) {
		input_map->action_add_event(in_shortcut_path, event);
	}

	if (view_3d_controller.is_valid()) {
		_update_view_3d_controller();
	}
}

void Entity3DEditorViewport::_load_viewport_inputs() {
	// A shortcut with Key::NONE has no events, so its action starts empty.
	static const ViewportShortcut SHORTCUTS[] = {
		{ "spatial_editor/viewport_orbit_modifier_1", TTRC("Viewport Orbit Modifier 1"), Key::NONE, false },
		{ "spatial_editor/viewport_orbit_modifier_2", TTRC("Viewport Orbit Modifier 2"), Key::NONE, false },
		{ "spatial_editor/viewport_orbit_snap_modifier_1", TTRC("Viewport Orbit Snap Modifier 1"), Key::ALT, false },
		{ "spatial_editor/viewport_orbit_snap_modifier_2", TTRC("Viewport Orbit Snap Modifier 2"), Key::NONE, false },
		{ "spatial_editor/viewport_pan_modifier_1", TTRC("Viewport Pan Modifier 1"), Key::SHIFT, false },
		{ "spatial_editor/viewport_pan_modifier_2", TTRC("Viewport Pan Modifier 2"), Key::NONE, false },
		{ "spatial_editor/viewport_zoom_modifier_1", TTRC("Viewport Zoom Modifier 1"), Key::CTRL, false },
		{ "spatial_editor/viewport_zoom_modifier_2", TTRC("Viewport Zoom Modifier 2"), Key::NONE, false },
		{ "spatial_editor/freelook_left", TTRC("Freelook Left"), Key::A, true },
		{ "spatial_editor/freelook_right", TTRC("Freelook Right"), Key::D, true },
		{ "spatial_editor/freelook_forward", TTRC("Freelook Forward"), Key::W, true },
		{ "spatial_editor/freelook_backwards", TTRC("Freelook Backwards"), Key::S, true },
		{ "spatial_editor/freelook_up", TTRC("Freelook Up"), Key::E, true },
		{ "spatial_editor/freelook_down", TTRC("Freelook Down"), Key::Q, true },
		{ "spatial_editor/freelook_speed_modifier", TTRC("Freelook Speed Modifier"), Key::SHIFT, false },
		{ "spatial_editor/freelook_slow_modifier", TTRC("Freelook Slow Modifier"), Key::ALT, false },
	};
	for (const ViewportShortcut &entry : SHORTCUTS) {
		register_shortcut_action(entry.path, entry.label, entry.key, entry.physical);
	}
}

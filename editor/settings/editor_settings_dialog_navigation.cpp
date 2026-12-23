/**************************************************************************/
/*  editor_settings_dialog_navigation.cpp                                 */

// The 3D navigation presets and the settings hints that follow from them.

#include "core/input/input_event.h"
#include "core/input/shortcut.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/editor_settings_dialog.h"
#include "scene/debugger/view_spatial_controller.h"

// The keys held while dragging in the 3D view. A preset lists its keys in this
// order, two for each of orbit, pan, zoom and orbit snap.
static const char *const NAVIGATION_MODIFIER_SHORTCUTS[] = {
	"spatial_editor/viewport_orbit_modifier_1",
	"spatial_editor/viewport_orbit_modifier_2",
	"spatial_editor/viewport_pan_modifier_1",
	"spatial_editor/viewport_pan_modifier_2",
	"spatial_editor/viewport_zoom_modifier_1",
	"spatial_editor/viewport_zoom_modifier_2",
	"spatial_editor/viewport_orbit_snap_modifier_1",
	"spatial_editor/viewport_orbit_snap_modifier_2",
};

// Rebinding a snap key keeps the chosen preset, so only the keys before them count.
static constexpr int NAVIGATION_PRESET_MODIFIERS = 6;

// One each for orbit, pan and zoom.
static const char *const NAVIGATION_MOUSE_SETTINGS[] = {
	"editors/spatial/navigation/orbit_mouse_button",
	"editors/spatial/navigation/pan_mouse_button",
	"editors/spatial/navigation/zoom_mouse_button",
};

struct EditorNavigationPreset {
	View3DController::NavigationScheme scheme;
	View3DController::NavigationMouseButton orbit;
	View3DController::NavigationMouseButton pan;
	View3DController::NavigationMouseButton zoom;
	bool emulate_3_button_mouse;
	Key modifiers[8];
};

static constexpr View3DController::NavigationMouseButton LEFT = View3DController::NAV_MOUSE_BUTTON_LEFT;
static constexpr View3DController::NavigationMouseButton MIDDLE = View3DController::NAV_MOUSE_BUTTON_MIDDLE;
static constexpr View3DController::NavigationMouseButton RIGHT = View3DController::NAV_MOUSE_BUTTON_RIGHT;

// The custom scheme has no entry, as it keeps whatever is set.
static constexpr EditorNavigationPreset NAVIGATION_PRESETS[] = {
	{ View3DController::NAV_SCHEME_ORBLIT, MIDDLE, MIDDLE, MIDDLE, false,
			{ Key::NONE, Key::NONE, Key::SHIFT, Key::NONE, Key::CTRL, Key::NONE, Key::ALT, Key::NONE } },
	{ View3DController::NAV_SCHEME_MAYA, LEFT, MIDDLE, RIGHT, false,
			{ Key::ALT, Key::NONE, Key::NONE, Key::NONE, Key::ALT, Key::NONE, Key::NONE, Key::NONE } },
	{ View3DController::NAV_SCHEME_MODO, LEFT, LEFT, LEFT, false,
			{ Key::ALT, Key::NONE, Key::SHIFT, Key::ALT, Key::ALT, Key::CTRL, Key::NONE, Key::NONE } },
	{ View3DController::NAV_SCHEME_TABLET, MIDDLE, MIDDLE, MIDDLE, true,
			{ Key::ALT, Key::NONE, Key::SHIFT, Key::NONE, Key::CTRL, Key::NONE, Key::NONE, Key::NONE } },
};

static void _editor_settings_apply_preset(const EditorNavigationPreset &in_preset) {
	EditorSettings *settings = EditorSettings::get_singleton();
	settings->set_manually(NAVIGATION_MOUSE_SETTINGS[0], (int)in_preset.orbit);
	settings->set_manually(NAVIGATION_MOUSE_SETTINGS[1], (int)in_preset.pan);
	settings->set_manually(NAVIGATION_MOUSE_SETTINGS[2], (int)in_preset.zoom);
	settings->set_manually("editors/spatial/navigation/emulate_3_button_mouse", in_preset.emulate_3_button_mouse);

	for (int i = 0; i < 8; i++) {
		// No key means no binding at all, not a binding to nothing.
		Array events;
		if (in_preset.modifiers[i] != Key::NONE) {
			events.push_back(InputEventKey::create_reference(in_preset.modifiers[i]));
		}
		settings->get_shortcut(NAVIGATION_MODIFIER_SHORTCUTS[i])->set_events(events);
	}
}

void EditorSettingsDialog::update_3d_navigation_preset() {
	const int scheme = GET_EDITOR_SETTING("editors/spatial/navigation/navigation_scheme");
	for (const EditorNavigationPreset &preset : NAVIGATION_PRESETS) {
		if (preset.scheme == scheme) {
			_editor_settings_apply_preset(preset);
			return;
		}
	}
}

bool EditorSettingsDialog::_is_navigation_modifier(const String &in_path) {
	for (int i = 0; i < NAVIGATION_PRESET_MODIFIERS; i++) {
		if (in_path == NAVIGATION_MODIFIER_SHORTCUTS[i]) {
			return true;
		}
	}
	return false;
}

// The keys bound to a shortcut, ready to go in front of a mouse button name.
static String _editor_settings_held_keys(const String &in_shortcut) {
	const Ref<Shortcut> shortcut = EditorSettings::get_singleton()->get_shortcut(in_shortcut);
	if (shortcut.is_null()) {
		return String();
	}

	String keys;
	for (const Ref<InputEvent> event : shortcut->get_events()) {
		keys += event->as_text() + " + ";
	}
	return keys;
}

// The mouse button enums name the keys that have to be held with each button.
void EditorSettingsDialog::_update_dynamic_property_hints() {
	EditorSettings *settings = EditorSettings::get_singleton();
	for (int i = 0; i < 3; i++) {
		const String held = _editor_settings_held_keys(NAVIGATION_MODIFIER_SHORTCUTS[i * 2]) + _editor_settings_held_keys(NAVIGATION_MODIFIER_SHORTCUTS[i * 2 + 1]);
		const String buttons = held + "Left Mouse," + held + "Middle Mouse," + held + "Right Mouse," + held + "Mouse Button 4," + held + "Mouse Button 5";
		// Adding a hint replaces the one already there.
		settings->add_property_hint(PropertyInfo(Variant::INT, NAVIGATION_MOUSE_SETTINGS[i], PROPERTY_HINT_ENUM, buttons));
	}
}

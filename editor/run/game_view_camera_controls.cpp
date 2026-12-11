/**************************************************************************/
/*  game_view_camera_controls.cpp                                         */

#include "game_view_camera_controls.h"

#include "core/object/callable_mp.h"
#include "editor/run/game_view_widgets.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/box_container.h"

void GameViewCameraControls::_override_toggled(bool in_pressed) {
	changed.call();
	debugger->set_camera_override(in_pressed);
}

void GameViewCameraControls::_option_picked(int in_option) {
	switch (in_option) {
		case OPTION_RESET_2D:
			debugger->reset_camera_2d_position();
			break;
		case OPTION_RESET_3D:
			debugger->reset_camera_3d_position();
			break;
		default:
			_set_manipulate_mode(in_option);
			break;
	}
}

// An unknown saved value leaves both modes unchecked.
void GameViewCameraControls::_set_manipulate_mode(int in_option) {
	PopupMenu *menu = options->get_popup();
	for (int i = 0; i < menu->get_item_count(); i++) {
		menu->set_item_checked(i, false);
	}
	if (in_option != OPTION_MODE_INGAME && in_option != OPTION_MODE_EDITORS) {
		return;
	}

	debugger->set_camera_manipulate_mode(in_option == OPTION_MODE_INGAME ? EditorDebuggerNode::OVERRIDE_INGAME : EditorDebuggerNode::OVERRIDE_EDITORS);
	menu->set_item_checked(menu->get_item_index(in_option), true);
	changed.call();
	EditorSettings::get_singleton()->set_project_metadata("game_view", "camera_override_mode", in_option);
}

// The camera can only be reset while it is taken over from inside the game.
void GameViewCameraControls::show_sessions(bool in_empty) {
	override_button->set_disabled(in_empty);

	PopupMenu *menu = options->get_popup();
	const bool can_reset = !in_empty && override_button->is_pressed() && menu->is_item_checked(menu->get_item_index(OPTION_MODE_INGAME));
	menu->set_item_disabled(OPTION_RESET_2D, !can_reset);
	menu->set_item_disabled(OPTION_RESET_3D, !can_reset);

	if (in_empty) {
		release_override();
	}
}

void GameViewCameraControls::release_override() {
	override_button->set_pressed(false);
}

void GameViewCameraControls::restore_mode() {
	_option_picked(EditorSettings::get_singleton()->get_project_metadata("game_view", "camera_override_mode", 0));
}

GameViewCameraControls::GameViewCameraControls(const Ref<GameViewDebugger> &in_debugger, const Callable &in_changed) :
		debugger(in_debugger), changed(in_changed) {
	override_button = GameViewWidgets::add_flat_button(get_box(), CACHED_NAME("Camera"));
	override_button->set_toggle_mode(true);
	override_button->set_tooltip_text(TTRC("Override the in-game camera."));
	override_button->connect(SCENE_NAME(toggled), member_callable(this, &GameViewCameraControls::_override_toggled));

	options = GameViewWidgets::add_dropdown(get_box(), TTRC("Camera override options."));
	PopupMenu *menu = options->get_popup();
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &GameViewCameraControls::_option_picked));
	menu->add_item(TTRC("Reset 2D Camera"), OPTION_RESET_2D);
	menu->add_item(TTRC("Reset 3D Camera"), OPTION_RESET_3D);
	menu->add_separator();
	menu->add_radio_check_item(TTRC("Manipulate In-Game"), OPTION_MODE_INGAME);
	menu->set_item_checked(menu->get_item_index(OPTION_MODE_INGAME), true);
	menu->add_radio_check_item(TTRC("Manipulate From Editors"), OPTION_MODE_EDITORS);
}

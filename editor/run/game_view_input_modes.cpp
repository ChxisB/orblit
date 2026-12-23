/**************************************************************************/
/*  game_view_input_modes.cpp                                             */

#include "game_view_input_modes.h"

#include "editor/run/game_view_widgets.h"
#include "scene/ui/box_container.h"

struct GameViewInputMode {
	const char *text;
	const char *icon;
	const char *tooltip;
};

// In the order of the node types.
static const GameViewInputMode GAME_VIEW_INPUT_MODES[RuntimeEntitySelect::NODE_TYPE_MAX] = {
	{ TTRC("Input"), "InputEventJoypadMotion", TTRC("Allow game input as usual.") },
	{ TTRC("2D"), "2DNodes", TTRC("Disable game input to allow selecting Node2Ds and Controls, as well as manipulate the 2D camera.") },
	{ TTRC("3D"), "Entity3D", TTRC("Disable game input to allow selecting Node3Ds and manipulating the 3D camera.") },
};

void GameViewInputModes::release_selection() {
	buttons[RuntimeEntitySelect::NODE_TYPE_NONE]->set_pressed(true);
	// Pressing from code does not emit the signal a click would.
	picked.call(RuntimeEntitySelect::NODE_TYPE_NONE);
}

void GameViewInputModes::set_spatial_available(bool in_available) {
	if (!in_available && buttons[RuntimeEntitySelect::NODE_TYPE_3D]->is_pressed()) {
		release_selection();
	}
	buttons[RuntimeEntitySelect::NODE_TYPE_3D]->set_visible(in_available);
}

bool GameViewInputModes::is_input_only() const {
	return buttons[RuntimeEntitySelect::NODE_TYPE_NONE]->is_pressed();
}

GameViewInputModes::GameViewInputModes(const Callable &in_picked) :
		picked(in_picked) {
	Ref<ButtonGroup> group;
	group.instantiate();

	for (int type = 0; type < RuntimeEntitySelect::NODE_TYPE_MAX; type++) {
		const GameViewInputMode &mode = GAME_VIEW_INPUT_MODES[type];
		Button *button = GameViewWidgets::add_tool_button(get_box(), mode.icon, group);
		button->set_text(mode.text);
		button->set_theme_type_variation("FlatButtonNoIconTint");
		button->connect(SCENE_NAME(pressed), picked.bind(type));
		button->set_tooltip_text(mode.tooltip);
		buttons[type] = button;
	}
	buttons[RuntimeEntitySelect::NODE_TYPE_NONE]->set_pressed(true);
}

/**************************************************************************/
/*  game_view_input_modes.h                                               */

#pragma once

#include "editor/widgets/editor_toolbar_group.h"
#include "scene/debugger/runtime_entity_select.h"

class Button;

// Whether clicks play the game or select 2D or 3D things in it.
class GameViewInputModes final : public EditorToolbarGroup {
	ORBLIT_CLASS(GameViewInputModes, EditorToolbarGroup);

	Button *buttons[RuntimeEntitySelect::NODE_TYPE_MAX] = {};
	Callable picked;

public:
	// Goes back to plain game input.
	void release_selection();
	// Hides 3D selection when the profile has no 3D.
	void set_spatial_available(bool in_available);
	[[nodiscard]] bool is_input_only() const;

	// The callback takes the chosen node type.
	GameViewInputModes(const Callable &in_picked);
};

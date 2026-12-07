/**************************************************************************/
/*  floating_docks.h                                                      */

#pragma once

#include "scene/ui/control.h"

class Button;
class EditorDock;
class MenuButton;
class PanelContainer;
class PopupMenu;
class TextureRect;
class VBoxContainer;

// The floating layout. A rail of dock buttons sits over the viewport. A dock that is not pinned to
// a side lives in a card over the viewport, on the side of the slot it came from. One card shows
// per side, so the viewport is never buried.
class FloatingDocks final : public Control {
	ORBLIT_CLASS(FloatingDocks, Control);

	struct Card {
		EditorDock *dock = nullptr;
		bool right = false;
		PanelContainer *panel = nullptr;
		TextureRect *icon = nullptr;
		MenuButton *menu = nullptr;
		Button *pin_button = nullptr;
		Button *rail_button = nullptr;
		Control *content = nullptr;
	};

	PanelContainer *rail = nullptr;
	VBoxContainer *rail_buttons = nullptr;
	LocalVector<Card> cards;

	int _find(const EditorDock *in_dock) const;
	void _set_shown(const Card &in_card, bool in_shown);
	void _rail_toggled(bool in_pressed, EditorDock *in_dock);
	void _menu_selected(int in_id_arg, EditorDock *in_dock);
	void _update_menu(PopupMenu *in_popup, const EditorDock *in_dock);
	void _pin(EditorDock *in_dock);
	void _update_theme_parts();
	void _update_rail();

protected:
	void _notification(int in_what);

public:
	// Returns the holder the dock goes into.
	Control *add_dock(EditorDock *in_dock, bool in_right_arg);
	void remove_dock(const EditorDock *in_dock);
	void show_dock(const EditorDock *in_dock);
	bool is_dock_shown(const EditorDock *in_dock) const;

	FloatingDocks();
};

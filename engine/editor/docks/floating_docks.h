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

	int _find(const EditorDock *p_dock) const;
	void _set_shown(const Card &p_card, bool p_shown);
	void _rail_toggled(bool p_pressed, EditorDock *p_dock);
	void _menu_selected(int p_id, EditorDock *p_dock);
	void _update_menu(PopupMenu *p_popup, const EditorDock *p_dock);
	void _pin(EditorDock *p_dock);
	void _update_theme_parts();
	void _update_rail();

protected:
	void _notification(int p_what);

public:
	// Returns the holder the dock goes into.
	Control *add_dock(EditorDock *p_dock, bool p_right);
	void remove_dock(const EditorDock *p_dock);
	void show_dock(const EditorDock *p_dock);
	bool is_dock_shown(const EditorDock *p_dock) const;

	FloatingDocks();
};

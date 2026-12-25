/**************************************************************************/
/*  editor_panel_menu.h                                                   */
/**************************************************************************/

#pragma once

#include "scene/ui/menu_button.h"

// The three dots in the top bar. The window has room for one side panel, so opening one shuts the rest.
class EditorPanelMenu final : public MenuButton {
	ORBLIT_CLASS(EditorPanelMenu, MenuButton);

	Vector<Control *> panels;

	void _panel_picked(int in_id);
	void _tick_open_panel();

protected:
	void _notification(int in_what);
	static void register_members() {}

public:
	void add_panel(const String &in_name, Control *in_panel, const Ref<Shortcut> &in_shortcut);

	EditorPanelMenu();
};

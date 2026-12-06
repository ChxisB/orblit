/**************************************************************************/
/*  editor_main_screen.h                                                  */

#pragma once

#include "editor/docks/dock_tab_container.h"

class ConfigFile;
class EditorDock;
class EditorPlugin;

class EditorMainScreen : public DockTabContainer {
	ORBLIT_CLASS(EditorMainScreen, DockTabContainer);

private:
	void _on_tab_changed(int in_tab);

protected:
	void _notification(int in_what);

	virtual void update_visibility() override { show(); } // Never hide main screen.
	virtual TabStyle get_tab_style() const override;
	virtual Rect2 get_drag_hint_rect() const override;
	virtual bool can_switch_dock() const override;

public:
	// A key press belongs to the view with focus. The Both screen puts two views on screen, so a view
	// that reads keys asks whether the focus sits in the other one.
	static bool is_focus_in_other_view(const Control *in_main_screen, const Control *in_view);

	void select_next();
	void select_prev();

	EditorMainScreen();
};

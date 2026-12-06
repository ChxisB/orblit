/**************************************************************************/
/*  editor_switcher.h                                                     */

#pragma once

#include "scene/ui/menu_button.h"

class TabContainer;

// The one drop-down in the header that picks the main screen. It reads the
// tabs of the container it is given, and the tab strip itself stays hidden.
class EditorSwitcher : public MenuButton {
	ORBLIT_CLASS(EditorSwitcher, MenuButton);

	TabContainer *tabs = nullptr;

	String _get_label(int in_index) const;
	void _update_label();
	void _fill_popup();
	void _on_id_pressed(int in_index);

protected:
	void _notification(int in_what);

public:
	EditorSwitcher(TabContainer *in_tabs);
};

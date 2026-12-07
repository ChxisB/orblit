/**************************************************************************/
/*  editor_toolbar_group.h                                                */

#pragma once

#include "scene/ui/panel_container.h"

class BoxContainer;

class EditorToolbarGroup : public PanelContainer {
	ORBLIT_CLASS(EditorToolbarGroup, PanelContainer);

	BoxContainer *box = nullptr;
	bool vertical = false;

	void _fit_thickness();

public:
	EditorToolbarGroup();

	static BoxContainer *create(Control *p_parent);

	BoxContainer *get_box() const { return box; }

	// A vertical group stacks its tools for a toolbar that runs down a side.
	void set_vertical(bool p_vertical);

protected:
	void _notification(int p_what);
};

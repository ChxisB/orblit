/**************************************************************************/
/*  graph_open_scripts.h                                                  */

#pragma once

#include "core/io/resource.h"
#include "scene/ui/box_container.h"

class FilterLineEdit;
class ItemList;

// The scripts open on the Logic screen. A graph hides the shared list, so its rail shows this one.
// A click opens a script, and the script on show is selected.
class GraphOpenScripts : public VBoxContainer {
	ORBLIT_CLASS(GraphOpenScripts, VBoxContainer);

	FilterLineEdit *filter = nullptr;
	ItemList *list = nullptr;
	Ref<Resource> current;

	void _fill();
	void _on_item_selected(int in_index);

public:
	void update_list(const Ref<Resource> &in_current);

	GraphOpenScripts();
};

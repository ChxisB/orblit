/**************************************************************************/
/*  graph_name_list.h                                                     */

#pragma once

#include "core/variant/callable.h"
#include "scene/ui/popup.h"

class ItemList;
class LineEdit;

// A search box over the names a step parameter may hold. A pick goes to the callback given with the names.
class GraphNameList final : public PopupPanel {
	ORBLIT_CLASS(GraphNameList, PopupPanel);

	PackedStringArray names;
	Callable on_picked;
	LineEdit *search = nullptr;
	ItemList *list = nullptr;

	void _refresh();
	void _pick_selected();

public:
	void show_names(const PackedStringArray &in_names, const Point2i &in_screen_position, const Callable &in_on_picked);

	GraphNameList();
};

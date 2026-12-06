/**************************************************************************/
/*  graph_palette.h                                                       */

#pragma once

#include "core/io/resource.h"
#include "core/variant/array.h"
#include "core/variant/callable.h"
#include "scene/ui/popup.h"

class LineEdit;
class Tree;
class TreeItem;

// What a wire dragged from a port needs of a new step. The side is "", "input" or "output", and the sort is "flow" or "data".
struct GraphPaletteFilter {
	String side;
	int type = 0;
	String sort = "flow";
};

// A search box over the steps a function can add. A pick goes to the callback as the entry of the script document.
class GraphPalette : public PopupPanel {
	ORBLIT_CLASS(GraphPalette, PopupPanel);

	// shortcut: a search lists this many steps at most. Page the list when a search needs more.
	static constexpr int MAX_SHOWN = 200;

	Ref<Resource> script;
	GraphPaletteFilter filter;
	Callable on_picked;
	LineEdit *search = nullptr;
	Tree *tree = nullptr;
	Array entries;

	void _refresh();
	void _pick_selected();

public:
	void show_for(const Ref<Resource> &in_script, const GraphPaletteFilter &in_filter, const Point2i &in_screen_position);

	explicit GraphPalette(const Callable &in_on_picked);
};

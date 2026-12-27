/**************************************************************************/
/*  tool_dock.h                                                           */

#pragma once

#include "scene/ui/container.h"

class FlowContainer;

// Floats a wrapping toolbar over its content, against one side. The content fills the dock.
// The dock reports how far it reaches in from its side, so the content can keep its own
// corner items clear of it.
class ToolDock : public Container {
	ORBLIT_CLASS(ToolDock, Container);

	Side side = SIDE_BOTTOM;
	Control *content = nullptr;
	FlowContainer *flow = nullptr;
	Rect2 clear_rect;

	bool _is_horizontal() const;
	Rect2 _get_clear_area() const;
	void _place_flow();

protected:
	void _notification(int in_what);

public:
	// The toolbar's groups go in this flow.
	FlowContainer *get_flow() const { return flow; }

	void set_content(Control *in_content_arg);

	// Runs the toolbar along a side. Call it after the groups are in the flow, because it turns each one.
	void set_side(Side in_side);
	Side get_side() const { return side; }

	// The part of the dock nothing lies over. The toolbar stays inside it. An empty one means all of it.
	void set_clear_rect(const Rect2 &in_rect);

	// The space the toolbar covers from its side, with the gap to the edge. Zero while it is empty.
	int get_inset() const;
	// How far the content's corner items keep from a side, past what covers it and the toolbar.
	int get_margin(Side in_side) const;

	virtual Size2 get_minimum_size() const override;

	ToolDock();
};

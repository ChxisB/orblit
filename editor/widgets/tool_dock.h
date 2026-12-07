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

	bool _is_horizontal() const;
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

	// The space the toolbar covers from its side, with the gap to the edge. Zero while it is empty.
	int get_inset() const;

	virtual Size2 get_minimum_size() const override;

	ToolDock();
};

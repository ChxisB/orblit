/**************************************************************************/
/*  tooltip_arrow.h                                                       */

#pragma once

#include "scene/ui/control.h"

class StyleBoxFlat;

// Where a tooltip card goes so that an arrow on one edge of it points at a target.
struct TooltipPlacement {
	struct Request {
		Rect2 target; // The control the tooltip describes, in screen space.
		Point2 cursor;
		Size2 card;
		Rect2 visible; // Where the card may go.
		int arrow = 0; // The arrow's height. The card stands this far from the target, plus a small clearance.
		int inset = 0; // The least distance from a card corner to the arrow tip.
		int margin = 0; // The least distance from the card to the edge of `visible`, when the card fits with it.
	};

	Rect2 card;
	Side side = SIDE_TOP; // The card edge that carries the arrow.
	float tip = 0; // The arrow tip along that edge, from the card's origin.

	[[nodiscard]] static TooltipPlacement place(const Request &in_request);
};

// Draws the arrow of a tooltip into the margin that the card style's shadow leaves around the card.
// The arrow is as tall as that margin. A popup has the margin on every side with its card at the
// margin's depth from each window edge.
class TooltipArrow final : public Control {
	ORBLIT_CLASS(TooltipArrow, Control);

	Side side;
	float tip;
	Size2 card;
	Ref<StyleBoxFlat> style;

protected:
	void _notification(int in_what);

public:
	// How tall an arrow is for a card style. Zero when the style leaves no margin.
	[[nodiscard]] static int get_height(const Ref<StyleBoxFlat> &in_style);

	// `tip` runs along the card edge from the card's origin. `card` is the card's size.
	TooltipArrow(Side in_side, float in_tip, const Size2 &in_card, const Ref<StyleBoxFlat> &in_style);
};

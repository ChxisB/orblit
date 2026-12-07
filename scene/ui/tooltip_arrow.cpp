/**************************************************************************/
/*  tooltip_arrow.cpp                                                     */

#include "tooltip_arrow.h"

#include "scene/resources/style_box_flat.h"

// How far the arrow tip stops short of the target.
static constexpr int CLEARANCE = 2;

static bool _is_beside(Side in_side) {
	return in_side == SIDE_LEFT || in_side == SIDE_RIGHT;
}

// The card on one side of the target. The arrow tip is anchored on the target and the card is kept on screen along that side.
static TooltipPlacement _place_on(Side in_side, const TooltipPlacement::Request &in_request, const Rect2 &in_target) {
	// The axis the card steps away from the target on, and the axis it slides along.
	const int across = _is_beside(in_side) ? 0 : 1;
	const int along = 1 - across;
	const float gap = in_request.arrow + CLEARANCE;
	const Rect2 &visible = in_request.visible;
	const float extent = in_request.card[along];

	Point2 origin;
	// An arrow on the top or left edge means the card follows the target.
	const bool follows = in_side == SIDE_TOP || in_side == SIDE_LEFT;
	origin[across] = follows ? in_target.get_end()[across] + gap : in_target.position[across] - gap - in_request.card[across];

	// A card longer than its target centers on it. A longer target is pointed at near the cursor.
	const float anchor = in_target.size[along] < extent ? in_target.get_center()[along] : CLAMP(in_request.cursor[along], in_target.position[along], in_target.get_end()[along]);
	origin[along] = CLAMP(anchor - extent / 2, visible.position[along], visible.get_end()[along] - extent);

	// A card too short for both insets takes its middle.
	const float reach = MIN(float(in_request.inset), extent / 2);

	TooltipPlacement placement;
	placement.card = Rect2(origin, in_request.card);
	placement.side = in_side;
	placement.tip = CLAMP(anchor - origin[along], reach, extent - reach);
	return placement;
}

TooltipPlacement TooltipPlacement::place(const Request &in_request) {
	// The card keeps clear of the screen edge, unless it cannot fit that way.
	Request request = in_request;
	const Rect2 inner = in_request.visible.grow(-in_request.margin);
	if (inner.size.x >= in_request.card.x && inner.size.y >= in_request.card.y) {
		request.visible = inner;
	}

	// A target bigger than this box around the cursor counts as the part of it in the box.
	static const Size2 near_cursor(96, 48);
	const Rect2 cropped = request.target.intersection(Rect2(request.cursor - near_cursor, near_cursor * 2));
	const Rect2 target = cropped.has_area() ? cropped : request.target;

	// Below the target first, then above it, then to its right, then to its left.
	static const Side order[] = { SIDE_TOP, SIDE_BOTTOM, SIDE_LEFT, SIDE_RIGHT };
	for (const Side side : order) {
		const TooltipPlacement placement = _place_on(side, request, target);
		if (request.visible.encloses(placement.card)) {
			return placement;
		}
	}

	// Nothing fits, so keep the card on screen even if it crowds the target.
	TooltipPlacement placement = _place_on(SIDE_TOP, request, target);
	placement.card.position = placement.card.position.clamp(request.visible.position, request.visible.get_end() - request.card);
	return placement;
}

int TooltipArrow::get_height(const Ref<StyleBoxFlat> &in_style) {
	return in_style.is_valid() ? in_style->get_shadow_size() : 0;
}

void TooltipArrow::_notification(int in_what) {
	if (in_what != NOTIFICATION_DRAW || style.is_null()) {
		return;
	}

	const float height = get_height(style);
	const float line = style->get_border_width_min();

	// A point on the arrow. `u` runs along the card edge from the tip, `v` runs out from the edge.
	const auto point = [&](float in_u_arg, float in_v_arg) {
		const float along = height + tip + in_u_arg;
		switch (side) {
			case SIDE_TOP:
				return Point2(along, height - in_v_arg);
			case SIDE_BOTTOM:
				return Point2(along, height + card.height + in_v_arg);
			case SIDE_LEFT:
				return Point2(height - in_v_arg, along);
			default:
				return Point2(height + card.width + in_v_arg, along);
		}
	};

	// The fill reaches under the card border, so the border does not cut across the arrow's base.
	Vector<Point2> fill;
	fill.push_back(point(-height, 0));
	fill.push_back(point(0, height));
	fill.push_back(point(height, 0));
	fill.push_back(point(height, -line));
	fill.push_back(point(-height, -line));
	draw_colored_polygon(fill, style->get_bg_color());

	if (line > 0) {
		Vector<Point2> edge;
		edge.push_back(point(-height, 0));
		edge.push_back(point(0, height));
		edge.push_back(point(height, 0));
		draw_polyline(edge, style->get_border_color(), line, true);
	}
}

TooltipArrow::TooltipArrow(Side in_side, float in_tip, const Size2 &in_card, const Ref<StyleBoxFlat> &in_style) :
		side(in_side), tip(in_tip), card(in_card), style(in_style) {
	// The arrow is only drawn. The popup lays out its other children and leaves a top-level one alone.
	set_as_top_level(true);
	set_mouse_filter(MOUSE_FILTER_IGNORE);
}

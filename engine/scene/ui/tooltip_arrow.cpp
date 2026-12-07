/**************************************************************************/
/*  tooltip_arrow.cpp                                                     */

#include "tooltip_arrow.h"

#include "scene/resources/style_box_flat.h"

// How far the arrow tip stops short of the target.
static constexpr int CLEARANCE = 2;

static bool _is_beside(Side p_side) {
	return p_side == SIDE_LEFT || p_side == SIDE_RIGHT;
}

// The card on one side of the target. The arrow tip is anchored on the target and the card is kept on screen along that side.
static TooltipPlacement _place_on(Side p_side, const TooltipPlacement::Request &p_request, const Rect2 &p_target) {
	// The axis the card steps away from the target on, and the axis it slides along.
	const int across = _is_beside(p_side) ? 0 : 1;
	const int along = 1 - across;
	const float gap = p_request.arrow + CLEARANCE;
	const Rect2 &visible = p_request.visible;
	const float extent = p_request.card[along];

	Point2 origin;
	// An arrow on the top or left edge means the card follows the target.
	const bool follows = p_side == SIDE_TOP || p_side == SIDE_LEFT;
	origin[across] = follows ? p_target.get_end()[across] + gap : p_target.position[across] - gap - p_request.card[across];

	// A card longer than its target centers on it. A longer target is pointed at near the cursor.
	const float anchor = p_target.size[along] < extent ? p_target.get_center()[along] : CLAMP(p_request.cursor[along], p_target.position[along], p_target.get_end()[along]);
	origin[along] = CLAMP(anchor - extent / 2, visible.position[along], visible.get_end()[along] - extent);

	// A card too short for both insets takes its middle.
	const float reach = MIN(float(p_request.inset), extent / 2);

	TooltipPlacement placement;
	placement.card = Rect2(origin, p_request.card);
	placement.side = p_side;
	placement.tip = CLAMP(anchor - origin[along], reach, extent - reach);
	return placement;
}

TooltipPlacement TooltipPlacement::place(const Request &p_request) {
	// The card keeps clear of the screen edge, unless it cannot fit that way.
	Request request = p_request;
	const Rect2 inner = p_request.visible.grow(-p_request.margin);
	if (inner.size.x >= p_request.card.x && inner.size.y >= p_request.card.y) {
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

int TooltipArrow::get_height(const Ref<StyleBoxFlat> &p_style) {
	return p_style.is_valid() ? p_style->get_shadow_size() : 0;
}

void TooltipArrow::_notification(int p_what) {
	if (p_what != NOTIFICATION_DRAW || style.is_null()) {
		return;
	}

	const float height = get_height(style);
	const float line = style->get_border_width_min();

	// A point on the arrow. `u` runs along the card edge from the tip, `v` runs out from the edge.
	const auto point = [&](float p_u, float p_v) {
		const float along = height + tip + p_u;
		switch (side) {
			case SIDE_TOP:
				return Point2(along, height - p_v);
			case SIDE_BOTTOM:
				return Point2(along, height + card.height + p_v);
			case SIDE_LEFT:
				return Point2(height - p_v, along);
			default:
				return Point2(height + card.width + p_v, along);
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

TooltipArrow::TooltipArrow(Side p_side, float p_tip, const Size2 &p_card, const Ref<StyleBoxFlat> &p_style) :
		side(p_side), tip(p_tip), card(p_card), style(p_style) {
	// The arrow is only drawn. The popup lays out its other children and leaves a top-level one alone.
	set_as_top_level(true);
	set_mouse_filter(MOUSE_FILTER_IGNORE);
}

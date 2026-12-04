/**************************************************************************/
/*  scroll_container_hints.cpp                                            */

#include "scene/ui/scroll_container.h"
#include "scene/ui/texture_rect.h"

namespace scroll_container_hints {

// When a hint may show at one end of the content.
enum HintNeed : uint8_t {
	HINT_NEVER,
	HINT_ALWAYS,
	// Only while the bar of the other axis is hidden, so the hint does not
	// pile up with that bar.
	HINT_IF_ALONE,
};

// What each hint mode asks for, per edge of the container.
struct HintRules {
	HintNeed top;
	HintNeed bottom;
	HintNeed left;
	HintNeed right;
};

HintRules get_hint_rules(ScrollContainer::ScrollHintMode in_mode) {
	switch (in_mode) {
		case ScrollContainer::SCROLL_HINT_MODE_ALL:
			return { HINT_IF_ALONE, HINT_IF_ALONE, HINT_IF_ALONE, HINT_IF_ALONE };
		case ScrollContainer::SCROLL_HINT_MODE_TOP_AND_LEFT:
			return { HINT_IF_ALONE, HINT_NEVER, HINT_IF_ALONE, HINT_NEVER };
		case ScrollContainer::SCROLL_HINT_MODE_BOTTOM_AND_RIGHT:
			return { HINT_NEVER, HINT_IF_ALONE, HINT_NEVER, HINT_IF_ALONE };
		case ScrollContainer::SCROLL_HINT_MODE_TOP_AND_BOTTOM:
			return { HINT_ALWAYS, HINT_ALWAYS, HINT_NEVER, HINT_NEVER };
		case ScrollContainer::SCROLL_HINT_MODE_LEFT_AND_RIGHT:
			return { HINT_NEVER, HINT_NEVER, HINT_ALWAYS, HINT_ALWAYS };
		case ScrollContainer::SCROLL_HINT_MODE_TOP:
			return { HINT_ALWAYS, HINT_NEVER, HINT_NEVER, HINT_NEVER };
		case ScrollContainer::SCROLL_HINT_MODE_BOTTOM:
			return { HINT_NEVER, HINT_ALWAYS, HINT_NEVER, HINT_NEVER };
		case ScrollContainer::SCROLL_HINT_MODE_LEFT:
			return { HINT_NEVER, HINT_NEVER, HINT_ALWAYS, HINT_NEVER };
		case ScrollContainer::SCROLL_HINT_MODE_RIGHT:
			return { HINT_NEVER, HINT_NEVER, HINT_NEVER, HINT_ALWAYS };
		case ScrollContainer::SCROLL_HINT_MODE_DISABLED:
			break;
	}
	return { HINT_NEVER, HINT_NEVER, HINT_NEVER, HINT_NEVER };
}

bool wants_hint(HintNeed in_need, bool in_cross_bar_visible) {
	return in_need == HINT_ALWAYS || (in_need == HINT_IF_ALONE && !in_cross_bar_visible);
}

// Whether content lies beyond each end of the window along one axis. The
// value is the bar position. A margin of one unit absorbs rounding.
struct AxisOverflow {
	bool before_start;
	bool after_end;

	bool is_scrolled() const { return before_start || after_end; }
};

AxisOverflow get_axis_overflow(float in_value, real_t in_content, real_t in_window) {
	return { in_value > 1, in_value < in_content - in_window - 1 };
}

} // namespace scroll_container_hints

// Shows an arrow at an edge when there is more content past it. Only one
// axis shows hints at a time. The vertical axis wins when its mode has a
// top or bottom hint and the content is scrolled vertically.
void ScrollContainer::refresh_scroll_hints() {
	using namespace scroll_container_hints;

	const Size2 size = get_size();
	const FrameMargins frame = get_frame_margins();
	const Size2 host_window = size - frame.leading() - frame.trailing();

	const AxisOverflow vertical_overflow = get_axis_overflow(v_bar->get_value(), scroll_extent.height, host_window.height);
	const AxisOverflow horizontal_overflow = get_axis_overflow(h_bar->get_value(), scroll_extent.width, host_window.width);

	const HintRules rules = get_hint_rules(scroll_hint_mode);
	const bool rtl = is_layout_rtl();
	const bool vertical = vertical_overflow.is_scrolled() && (rules.top != HINT_NEVER || rules.bottom != HINT_NEVER);

	// Horizontal hints swap their sides in a right-to-left layout.
	const AxisOverflow &overflow = vertical ? vertical_overflow : horizontal_overflow;
	const HintNeed start_need = vertical ? rules.top : (rtl ? rules.right : rules.left);
	const HintNeed end_need = vertical ? rules.bottom : (rtl ? rules.left : rules.right);
	const bool cross_bar_visible = get_bar(vertical ? AXIS_X : AXIS_Y)->is_visible();

	const HintPlacement start_placement = vertical ? HintPlacement::VERTICAL_START : HintPlacement::HORIZONTAL_START;
	const HintPlacement end_placement = vertical ? HintPlacement::VERTICAL_END : HintPlacement::HORIZONTAL_END;

	const bool show_start = overflow.before_start && wants_hint(start_need, cross_bar_visible);
	const bool show_end = overflow.after_end && wants_hint(end_need, cross_bar_visible);
	start_hint->set_visible(show_start && place_hint(start_hint, start_placement, size, rtl));
	end_hint->set_visible(show_end && place_hint(end_hint, end_placement, size, rtl));
}

// The hints span the container across their axis and are as thick as their
// icon along it. The end hints are anchored to the far side.
ScrollContainer::EdgePins ScrollContainer::get_hint_pins(HintPlacement in_placement, const Size2 &in_size, real_t in_extent, bool in_rtl) {
	switch (in_placement) {
		case HintPlacement::VERTICAL_START:
			return { EdgePin(ANCHOR_BEGIN, in_rtl ? -in_size.x : 0), EdgePin(ANCHOR_END, in_rtl ? 0 : in_size.x),
				EdgePin(ANCHOR_BEGIN, 0), EdgePin(ANCHOR_BEGIN, in_extent) };
		case HintPlacement::VERTICAL_END:
			return { EdgePin(ANCHOR_BEGIN, in_rtl ? -in_size.x : 0), EdgePin(ANCHOR_END, in_rtl ? 0 : in_size.x),
				EdgePin(ANCHOR_END, -in_extent), EdgePin(ANCHOR_END, 0) };
		case HintPlacement::HORIZONTAL_START:
			return { EdgePin(ANCHOR_BEGIN, in_rtl ? (in_size.x - in_extent) : 0), EdgePin(ANCHOR_BEGIN, in_rtl ? in_size.x : in_extent),
				EdgePin(ANCHOR_BEGIN, 0), EdgePin(ANCHOR_END, 0) };
		case HintPlacement::HORIZONTAL_END:
			break;
	}
	return { EdgePin(ANCHOR_END, in_rtl ? -in_size.x : -in_extent), EdgePin(ANCHOR_END, in_rtl ? (-in_size.x + in_extent) : 0),
		EdgePin(ANCHOR_BEGIN, 0), EdgePin(ANCHOR_END, 0) };
}

// Returns false when the theme has no icon for this hint, so it stays hidden.
bool ScrollContainer::place_hint(TextureRect *in_hint, HintPlacement in_placement, const Size2 &in_size, bool in_rtl) {
	const bool vertical = in_placement == HintPlacement::VERTICAL_START || in_placement == HintPlacement::VERTICAL_END;
	const Ref<Texture2D> &icon = vertical ? theme_cache.scroll_hint_vertical : theme_cache.scroll_hint_horizontal;
	if (icon.is_null()) {
		return false;
	}

	// One icon serves both ends. The end hint mirrors it to point back.
	if (in_placement == HintPlacement::VERTICAL_END) {
		in_hint->set_flip_h(false);
		in_hint->set_flip_v(true);
	} else if (in_placement == HintPlacement::HORIZONTAL_END) {
		in_hint->set_flip_h(true);
		in_hint->set_flip_v(false);
	}

	in_hint->set_texture(icon);
	in_hint->set_modulate(vertical ? theme_cache.scroll_hint_vertical_color : theme_cache.scroll_hint_horizontal_color);
	pin_edges(*in_hint, get_hint_pins(in_placement, in_size, vertical ? icon->get_height() : icon->get_width(), in_rtl));
	return true;
}

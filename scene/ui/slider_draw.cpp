/**************************************************************************/
/*  slider_draw.cpp                                                       */

#include "scene/ui/slider.h"
#include "scene/ui/slider_layout.h"

void Slider::draw_slider() {
	const RID item_rid = get_canvas_item();
	const Ref<Texture2D> grabber = get_grabber_icon();

	SliderLayout::Measures measures;
	measures.control_size = get_size();
	measures.track_minimum_size = theme_cache.slider_style->get_minimum_size();
	measures.grabber_icon_size = grabber->get_size();
	measures.tick_icon_size = theme_cache.tick_icon->get_size();
	measures.grabber_max_size = theme_cache.grabber_max_size;
	measures.tick_max_size = theme_cache.tick_max_size;
	measures.grabber_cross_offset = theme_cache.grabber_offset;
	measures.tick_gap = theme_cache.tick_offset;
	measures.center_grabber = theme_cache.center_grabber;
	measures.mirrored = is_layout_rtl();
	const SliderLayout layout(orientation, measures);

	// A range with no span has no ratio. The grabber rests at the start.
	const double raw_ratio = get_as_ratio();
	const double ratio = Math::is_nan(raw_ratio) ? 0 : raw_ratio;
	const Ref<StyleBox> &fill_style = is_highlighted() ? theme_cache.grabber_area_hl_style : theme_cache.grabber_area_style;

	theme_cache.slider_style->draw(item_rid, layout.get_track_rect());
	fill_style->draw(item_rid, layout.get_fill_rect(ratio));
	draw_ticks(item_rid, layout);
	grabber->draw_rect(item_rid, layout.get_grabber_rect(ratio));
}

void Slider::draw_ticks(const RID &in_canvas_item, const SliderLayout &in_layout) {
	// One tick is a point, not a division. The first and last tick sit on the
	// ends of the track and are skipped unless asked for.
	if (ticks <= 1) {
		return;
	}

	for (int index = 0; index < ticks; index++) {
		const bool on_border = index == 0 || index + 1 == ticks;
		if (on_border && !ticks_on_borders) {
			continue;
		}

		const Ref<Texture2D> &tick = theme_cache.tick_icon;
		switch (ticks_position) {
			case TICK_POSITION_BOTTOM_RIGHT: {
				tick->draw_rect(in_canvas_item, in_layout.get_tick_rect(index, ticks, SliderLayout::TICKS_AFTER_TRACK));
			} break;
			case TICK_POSITION_TOP_LEFT: {
				tick->draw_rect(in_canvas_item, in_layout.get_tick_rect(index, ticks, SliderLayout::TICKS_BEFORE_TRACK));
			} break;
			case TICK_POSITION_BOTH: {
				tick->draw_rect(in_canvas_item, in_layout.get_tick_rect(index, ticks, SliderLayout::TICKS_AFTER_TRACK));
				tick->draw_rect(in_canvas_item, in_layout.get_tick_rect(index, ticks, SliderLayout::TICKS_BEFORE_TRACK));
			} break;
			case TICK_POSITION_CENTER: {
				tick->draw_rect(in_canvas_item, in_layout.get_tick_rect(index, ticks, SliderLayout::TICKS_ON_TRACK));
			} break;
		}
	}
}

/**************************************************************************/
/*  slider_layout.cpp                                                     */

#include "slider_layout.h"

Size2 SliderLayout::fit_icon_size(const Size2 &in_size, int in_max_size) {
	const int longest = MAX(in_size.width, in_size.height);
	if (in_max_size <= 0 || longest <= in_max_size) {
		return in_size;
	}

	const double scale = (double)in_max_size / longest;
	return Size2((int)(in_size.width * scale), (int)(in_size.height * scale));
}

SliderLayout::SliderLayout(Orientation in_orientation, const Measures &in_measures) :
		orientation(in_orientation),
		size(in_measures.control_size),
		mirrored(in_measures.mirrored),
		grabber(fit_icon_size(in_measures.grabber_icon_size, in_measures.grabber_max_size).round()),
		tick(fit_icon_size(in_measures.tick_icon_size, in_measures.tick_max_size).round()),
		grabber_cross_offset(in_measures.grabber_cross_offset),
		tick_gap(in_measures.tick_gap) {
	const int main_axis = orientation;
	const int cross_axis = 1 - orientation;

	thickness = (int)in_measures.track_minimum_size[cross_axis];
	half_grabber = in_measures.center_grabber ? (int)(grabber[main_axis] / 2) : 0;
	travel = size[main_axis] - (in_measures.center_grabber ? 0 : grabber[main_axis]);
	tick_inset = (int)(grabber[main_axis] / 2 - tick[main_axis] / 2);
}

Rect2i SliderLayout::make_rect(int in_main_position, int in_cross_position, int in_main_length, int in_cross_length) const {
	if (orientation == VERTICAL) {
		return Rect2i(Point2i(in_cross_position, in_main_position), Size2i(in_cross_length, in_main_length));
	}
	return Rect2i(Point2i(in_main_position, in_cross_position), Size2i(in_main_length, in_cross_length));
}

Rect2i SliderLayout::get_track_rect() const {
	const int main_axis = orientation;
	const int cross_axis = 1 - orientation;

	// A vertical track centers with two separate halves. Every other part
	// centers with half of the difference. The two differ by a pixel when the
	// sizes are odd, and existing layouts depend on it.
	const int cross_start = orientation == VERTICAL ? size[cross_axis] / 2 - thickness / 2 : (size[cross_axis] - thickness) / 2;
	return make_rect(0, cross_start, size[main_axis], thickness);
}

Rect2i SliderLayout::get_fill_rect(double in_ratio) const {
	const int main_axis = orientation;
	const int cross_axis = 1 - orientation;
	const int cross_start = (size[cross_axis] - thickness) / 2;

	if (orientation == VERTICAL) {
		// The fill grows up from the bottom edge, so it is measured from there.
		const int start = (int)Math::round(size[main_axis] - travel * in_ratio - grabber[main_axis] / 2 + half_grabber);
		const int length = (int)Math::round(travel * in_ratio + grabber[main_axis] / 2 - half_grabber);
		return make_rect(start, cross_start, length, thickness);
	}

	const int end = (int)(travel * (mirrored ? 1 - in_ratio : in_ratio) + grabber[main_axis] / 2 - half_grabber);
	if (mirrored) {
		return make_rect(end, cross_start, size[main_axis] - end, thickness);
	}
	return make_rect(0, cross_start, end, thickness);
}

Rect2 SliderLayout::get_grabber_rect(double in_ratio) const {
	const int main_axis = orientation;
	const int cross_axis = 1 - orientation;

	const int cross_position = size[cross_axis] / 2 - grabber[cross_axis] / 2 + grabber_cross_offset;
	int main_position;
	if (orientation == VERTICAL) {
		main_position = (int)(size[main_axis] - in_ratio * travel - grabber[main_axis] + half_grabber);
	} else {
		main_position = (int)((mirrored ? 1 - in_ratio : in_ratio) * travel - half_grabber);
	}

	const Point2 position = Point2i(orientation == VERTICAL ? cross_position : main_position, orientation == VERTICAL ? main_position : cross_position);
	return Rect2(position, grabber);
}

int SliderLayout::get_tick_main_position(int in_index, int in_count) const {
	return (int)((in_index * travel / (in_count - 1)) + tick_inset - half_grabber);
}

Rect2i SliderLayout::get_tick_rect(int in_index, int in_count, TickSide in_side) const {
	const int main_axis = orientation;
	const int cross_axis = 1 - orientation;

	const int main_position = get_tick_main_position(in_index, in_count);
	const int main_length = (int)tick[main_axis];
	const int track_start = (size[cross_axis] - thickness) / 2;

	switch (in_side) {
		case TICKS_AFTER_TRACK:
			return make_rect(main_position, thickness + track_start + tick_gap, main_length, (int)tick[cross_axis]);
		case TICKS_BEFORE_TRACK:
			// A negative length makes the tick mirror away from the track.
			return make_rect(main_position, (int)(track_start - tick[cross_axis] - tick_gap), main_length, (int)-tick[cross_axis]);
		case TICKS_ON_TRACK:
			return make_rect(main_position, (int)((size[cross_axis] - tick[cross_axis]) / 2 + tick_gap), main_length, (int)tick[cross_axis]);
	}
	return Rect2i();
}

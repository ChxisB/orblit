/**************************************************************************/
/*  slider_layout.h                                                       */

#pragma once

#include "core/math/math_defs.h"
#include "core/math/rect2.h"
#include "core/math/rect2i.h"
#include "core/math/vector2.h"
#include "core/math/vector2i.h"

// Where each part of a slider sits inside its control. The "main" axis is
// the one the grabber moves along: y for a vertical slider, x for a
// horizontal one. The "cross" axis is the other one.
//
// The layout takes plain numbers, so it needs no scene. Which steps use
// integers and which use floats decides the pixel each part lands on, so
// they are written out the way existing layouts rely on.
class SliderLayout {
public:
	// Which side of the track a row of tick marks sits on.
	enum TickSide {
		TICKS_AFTER_TRACK, // Right of a vertical track, below a horizontal one.
		TICKS_BEFORE_TRACK, // Left of a vertical track, above a horizontal one.
		TICKS_ON_TRACK,
	};

	// Raw numbers taken from the control and its theme.
	struct Measures {
		Size2i control_size;
		Size2 track_minimum_size;
		Size2 grabber_icon_size;
		Size2 tick_icon_size;
		int grabber_max_size = 0;
		int tick_max_size = 0;
		int grabber_cross_offset = 0;
		int tick_gap = 0;
		bool center_grabber = false;
		// Only a horizontal slider mirrors. A vertical one always fills upward.
		bool mirrored = false;
	};

private:
	Orientation orientation;
	Size2i size;
	bool mirrored;
	int thickness;
	Size2 grabber;
	Size2 tick;
	int grabber_cross_offset;
	int tick_gap;
	// Half the grabber length when the grabber is centered on the value, else 0.
	int half_grabber;
	// How far the grabber moves along the main axis.
	double travel;
	// Moves a tick from the grabber's start to the grabber's center line.
	int tick_inset;

	Rect2i make_rect(int in_main_position, int in_cross_position, int in_main_length, int in_cross_length) const;
	int get_tick_main_position(int in_index, int in_count) const;

public:
	// Shrinks an icon so its longer side is at most `in_max_size`. A limit of
	// zero or less leaves the icon alone.
	[[nodiscard]] static Size2 fit_icon_size(const Size2 &in_size, int in_max_size);

	[[nodiscard]] Rect2i get_track_rect() const;
	// The part of the track between the start and the grabber. `in_ratio` is
	// how far along the range the value is, from 0 to 1.
	[[nodiscard]] Rect2i get_fill_rect(double in_ratio) const;
	[[nodiscard]] Rect2 get_grabber_rect(double in_ratio) const;
	[[nodiscard]] Rect2i get_tick_rect(int in_index, int in_count, TickSide in_side) const;

	SliderLayout(Orientation in_orientation, const Measures &in_measures);
};

/**************************************************************************/
/*  composition_guides.h                                                  */

#pragma once

#include "core/containers/vector.h"
#include "core/math/rect2.h"

// Shapes that help a person frame a shot: guide lines inside a frame, and the
// mask outside a frame of a fixed aspect ratio. These only compute shapes. The
// viewport draws them.
namespace CompositionGuides {

enum Guide {
	GUIDE_THIRDS,
	GUIDE_CENTER,
	GUIDE_DIAGONALS,
	GUIDE_SQUARE,
	GUIDE_MAX,
};

struct FrameRatio {
	const char *label;
	real_t ratio; // Width over height.
};

constexpr FrameRatio FRAME_RATIOS[] = {
	{ "4:3", real_t(4.0 / 3.0) },
	{ "16:9", real_t(16.0 / 9.0) },
	{ "21:9", real_t(21.0 / 9.0) },
	{ "2.39:1", real_t(2.39) },
};

constexpr int FRAME_RATIO_COUNT = sizeof(FRAME_RATIOS) / sizeof(FRAME_RATIOS[0]);

// The frame choices in a menu: none, the project window, then each fixed ratio.
constexpr int FRAME_NONE = 0;
constexpr int FRAME_PROJECT = 1;
constexpr int FRAME_FIRST_RATIO = 2;
constexpr int FRAME_CHOICE_COUNT = FRAME_FIRST_RATIO + FRAME_RATIO_COUNT;

// The largest rectangle of this ratio that fits in the size, centered. A ratio
// of zero or less gives the whole size.
Rect2 get_frame(const Size2 &in_size_arg, real_t in_ratio);

// The areas of the size that lie outside the frame. At most two.
Vector<Rect2> get_mask(const Size2 &in_size_arg, const Rect2 &in_frame_arg);

// Line ends, two points to a line, for each guide whose bit (1 << guide) is
// set in in_guides.
Vector<Point2> get_lines(const Rect2 &in_frame_arg, int in_guides);

} // namespace CompositionGuides

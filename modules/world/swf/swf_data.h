/**************************************************************************/
/*  swf_data.h                                                            */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/vector.h"
#include "core/math/color.h"
#include "core/math/rect2.h"
#include "core/math/transform_planar.h"

// What a parsed SWF file holds, in pixels. Shapes are already triangulated.

// The colour change of one placed object: out = in * mult + add.
struct SwfColorTransform {
	Color mult = Color(1, 1, 1, 1);
	Color add = Color(0, 0, 0, 0);

	[[nodiscard]] Color apply(const Color &p_color) const { return (p_color * mult + add).clamp(); }
	// The transform of a child placed inside an object that has this transform.
	[[nodiscard]] SwfColorTransform then(const SwfColorTransform &p_child) const { return { mult * p_child.mult, p_child.add * mult + add }; }
};

struct SwfFill {
	Color color;
	Vector<Point2> points;
	Vector<int> indices;
};

struct SwfStroke {
	Color color;
	real_t width = 1.0;
	Vector<Point2> points;
};

struct SwfShape {
	Vector<SwfFill> fills;
	Vector<SwfStroke> strokes;
};

// One object on the display list.
struct SwfItem {
	int depth = 0;
	int character = 0;
	// The frame of its timeline where this instance was placed. A nested clip counts its own frames from here.
	int since = 0;
	Transform2D transform;
	SwfColorTransform color;
	// A clip layer. Masks are not drawn.
	bool is_mask = false;
};

struct SwfTimeline {
	// The display list after each frame, back to front.
	Vector<Vector<SwfItem>> frames;

	// Maps the ticks since a timeline started to the frame it shows. Returns the ticks its
	// children count from. A timeline with one frame, or one that stopped on its last frame,
	// keeps counting so the clips inside it go on playing. The timeline must have a frame.
	[[nodiscard]] int resolve(int p_ticks, bool p_loop, int &r_frame) const {
		const int count = frames.size();
		p_ticks = MAX(p_ticks, 0);
		if (count == 1 || (!p_loop && p_ticks >= count - 1)) {
			r_frame = count - 1;
			return p_ticks;
		}
		r_frame = p_loop ? p_ticks % count : p_ticks;
		return r_frame;
	}
};

struct SwfData {
	Rect2 stage;
	real_t frame_rate = 12.0;
	Color background = Color(1, 1, 1);
	HashMap<int, SwfShape> shapes;
	HashMap<int, SwfTimeline> sprites;
	SwfTimeline root;
};

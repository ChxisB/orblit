/**************************************************************************/
/*  profiler_graph.h                                                      */

#pragma once

#include "core/containers/vector.h"
#include "core/math/color.h"
#include "core/math/math_funcs.h"
#include "scene/resources/image_texture.h"

class TextureRect;

// The graphs the profiler tabs paint pixel by pixel.
namespace ProfilerGraph {

struct Pixel {
	uint8_t r = 0;
	uint8_t g = 0;
	uint8_t b = 0;
	uint8_t a = 0;
};

// The average of the colors added into a cell, or the background when there
// are none. Every color added is opaque, so the alpha sum counts them.
[[nodiscard]] Pixel averaged(const Color &in_sum, const Pixel &in_background);

// A picture, kept with the texture that shows it.
class Canvas {
	Vector<uint8_t> bytes;
	Ref<ImageTexture> texture;
	uint8_t *writable = nullptr; // Good until show_in() shares the bytes.
	int width = 0;
	int height = 0;
	bool resized = false;
	Pixel background;

public:
	// Sizes the picture and clears it to the background color.
	void begin(int in_width, int in_height, const Color &in_background);
	void set_pixel(int in_x, int in_y, const Pixel &in_pixel);
	void show_in(TextureRect *in_view);

	[[nodiscard]] int get_width() const { return width; }
	[[nodiscard]] int get_height() const { return height; }
	[[nodiscard]] const Pixel &get_background() const { return background; }
};

inline void Canvas::set_pixel(int in_x, int in_y, const Pixel &in_pixel) {
	uint8_t *at = writable + (in_y * width + in_x) * 4;
	at[0] = in_pixel.r;
	at[1] = in_pixel.g;
	at[2] = in_pixel.b;
	at[3] = in_pixel.a;
}

// One pixel column of a line graph. Lines that cross a pixel share its color.
class PlotColumn {
	struct Cell {
		int r = 0;
		int g = 0;
		int b = 0;
		int lines = 0;
	};

	Vector<Cell> cells;

public:
	explicit PlotColumn(int in_height) { cells.resize(in_height); }
	void clear() { cells.fill(Cell()); }
	// Colors every row between two ends, both included, given in either order.
	void add_run(int in_from, int in_to, const Color &in_color);
	[[nodiscard]] Pixel pixel(int in_row, const Pixel &in_background) const;
};

// The part of a frame history that a zoomed and dragged graph shows.
class Zoom {
	float level = 0;
	float drag_remainder = 0; // Frames dragged that do not yet make a whole one.
	int center = -1;

public:
	[[nodiscard]] bool is_zoomed() const { return level > 0; }
	[[nodiscard]] float scale() const { return Math::exp(level); }
	[[nodiscard]] int shown(int64_t in_history) const { return int(in_history / Math::exp(level)); }
	[[nodiscard]] int first_shown(int64_t in_history) const;
	// The center only moves when zooming in from the whole history.
	void zoom_in(int in_center);
	void zoom_out();
	void drag(real_t in_frames) { drag_remainder += in_frames; }
	[[nodiscard]] bool has_whole_frame() const { return Math::abs(drag_remainder) > 1; }
	void move_by_whole_frames(int64_t in_history);
};

} // namespace ProfilerGraph

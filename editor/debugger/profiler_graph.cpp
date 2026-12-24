/**************************************************************************/
/*  profiler_graph.cpp                                                    */

#include "editor/debugger/profiler_graph.h"

#include "core/io/image.h"
#include "scene/ui/texture_rect.h"

namespace ProfilerGraph {

Pixel averaged(const Color &in_sum, const Pixel &in_background) {
	if (in_sum.a == 0) {
		return in_background;
	}
	const auto channel = [&in_sum](float in_total) {
		return uint8_t(CLAMP((in_total / in_sum.a) * 255.0, 0, 255));
	};
	return Pixel{ channel(in_sum.r), channel(in_sum.g), channel(in_sum.b), 255 };
}

void Canvas::begin(int in_width, int in_height, const Color &in_background) {
	width = in_width;
	height = in_height;
	const int length = width * height * 4;
	resized = bytes.size() != length;
	if (resized) {
		bytes.resize(length);
	}
	writable = bytes.ptrw();
	background = Pixel{
		uint8_t(Math::fast_ftoi(in_background.r * 255)),
		uint8_t(Math::fast_ftoi(in_background.g * 255)),
		uint8_t(Math::fast_ftoi(in_background.b * 255)),
		uint8_t(Math::fast_ftoi(in_background.a * 255)),
	};
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			set_pixel(x, y, background);
		}
	}
}

void Canvas::show_in(TextureRect *in_view) {
	const Ref<Image> image = Image::create_from_data(width, height, false, Image::FORMAT_RGBA8, bytes);
	// A texture can only be updated in place while its size stays the same.
	if (resized) {
		if (texture.is_null()) {
			texture.instantiate();
		}
		texture->set_image(image);
	}
	texture->update(image);
	in_view->set_texture(texture);
	in_view->queue_redraw();
}

void PlotColumn::add_run(int in_from, int in_to, const Color &in_color) {
	const int r = Math::fast_ftoi(CLAMP(in_color.r * 255, 0, 255));
	const int g = Math::fast_ftoi(CLAMP(in_color.g * 255, 0, 255));
	const int b = Math::fast_ftoi(CLAMP(in_color.b * 255, 0, 255));
	Cell *rows = cells.ptrw();
	for (int row = MIN(in_from, in_to); row <= MAX(in_from, in_to); row++) {
		rows[row].r += r;
		rows[row].g += g;
		rows[row].b += b;
		rows[row].lines++;
	}
}

Pixel PlotColumn::pixel(int in_row, const Pixel &in_background) const {
	const Cell &cell = cells[in_row];
	if (cell.lines == 0) {
		return in_background;
	}
	const Pixel blend{ uint8_t(cell.r / cell.lines), uint8_t(cell.g / cell.lines), uint8_t(cell.b / cell.lines), 255 };
	// A blend that comes out black reads as no line at all.
	const bool is_black = blend.r == 0 && blend.g == 0 && blend.b == 0;
	return is_black ? in_background : blend;
}

int Zoom::first_shown(int64_t in_history) const {
	const int count = shown(in_history);
	return int(CLAMP(center - count / 2, 0, in_history - count));
}

void Zoom::zoom_in(int in_center) {
	if (level == 0) {
		center = in_center;
	}
	level = MIN(0.05 + level, 2);
}

void Zoom::zoom_out() {
	level = MAX(-0.05 + level, 0);
}

void Zoom::move_by_whole_frames(int64_t in_history) {
	const int count = shown(in_history);
	const int step = int(drag_remainder);
	center = int(CLAMP(center - step, count / 2, in_history - count / 2));
	drag_remainder -= step;
}

} // namespace ProfilerGraph

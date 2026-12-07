/**************************************************************************/
/*  rts_fog_grid.h                                                        */

#pragma once

#include "core/containers/local_vector.h"
#include "core/io/image.h"
#include "core/math/math_funcs.h"
#include "core/math/vector2i.h"

// What each team can see. Every cell has one bit per team for "seen right now" and one for "seen at some time", so
// up to eight teams share two bytes a cell. Cells are whole numbers. The match turns world spots into cells.
class RtsFogGrid final {
public:
	static constexpr int MAX_TEAMS = 8;
	static constexpr int MAX_SIDE = 2048;

private:
	int width = 1;
	int height = 1;
	LocalVector<uint8_t> visible;
	LocalVector<uint8_t> explored;

	static bool is_team(int in_team) { return in_team >= 0 && in_team < MAX_TEAMS; }
	bool is_inside(int in_x_arg, int in_y_arg) const { return in_x_arg >= 0 && in_y_arg >= 0 && in_x_arg < width && in_y_arg < height; }
	int get_index(int in_x_arg, int in_y_arg) const { return in_y_arg * width + in_x_arg; }

public:
	RtsFogGrid() :
			RtsFogGrid(1, 1) {}

	// A side is at least one cell and at most MAX_SIDE.
	RtsFogGrid(int in_width_arg, int in_height_arg) :
			width(CLAMP(in_width_arg, 1, MAX_SIDE)), height(CLAMP(in_height_arg, 1, MAX_SIDE)) {
		visible.resize_initialized(width * height);
		explored.resize_initialized(width * height);
	}

	int get_width() const { return width; }
	int get_height() const { return height; }

	// Starts a new frame. What was seen before stays explored.
	void clear_visible() {
		for (uint8_t &cell : visible) {
			cell = 0;
		}
	}

	// Marks the cells within in_radius of in_center, clipped to the grid. A radius of zero marks the cell itself.
	// A team that does not exist is ignored.
	void reveal(int in_team, const Vector2i &in_center, float in_radius) {
		if (!is_team(in_team)) {
			return;
		}
		const float radius = Math::is_finite(in_radius) ? MAX(in_radius, 0.0f) : 0.0f;
		const int reach = int(Math::ceil(radius));
		const uint8_t bit = uint8_t(1 << in_team);
		for (int y = MAX(in_center.y - reach, 0); y <= MIN(in_center.y + reach, height - 1); y++) {
			for (int x = MAX(in_center.x - reach, 0); x <= MIN(in_center.x + reach, width - 1); x++) {
				const float dx = float(x - in_center.x);
				const float dy = float(y - in_center.y);
				if (dx * dx + dy * dy <= radius * radius) {
					visible[get_index(x, y)] |= bit;
					explored[get_index(x, y)] |= bit;
				}
			}
		}
	}

	bool is_visible(int in_team, int in_x_arg, int in_y_arg) const {
		return is_team(in_team) && is_inside(in_x_arg, in_y_arg) && (visible[get_index(in_x_arg, in_y_arg)] & (1 << in_team)) != 0;
	}

	bool is_explored(int in_team, int in_x_arg, int in_y_arg) const {
		return is_team(in_team) && is_inside(in_x_arg, in_y_arg) && (explored[get_index(in_x_arg, in_y_arg)] & (1 << in_team)) != 0;
	}

	// One pixel a cell with two channels: red is "seen now" and green is "seen once", each zero or 255. A team that
	// does not exist gets an image that is all zero.
	Ref<Image> get_image(int in_team) const {
		Vector<uint8_t> data;
		data.resize(width * height * 2);
		uint8_t *out = data.ptrw();
		for (int y = 0; y < height; y++) {
			for (int x = 0; x < width; x++) {
				const int i = get_index(x, y) * 2;
				out[i] = is_visible(in_team, x, y) ? 255 : 0;
				out[i + 1] = is_explored(in_team, x, y) ? 255 : 0;
			}
		}
		return Image::create_from_data(width, height, false, Image::FORMAT_RG8, data);
	}
};

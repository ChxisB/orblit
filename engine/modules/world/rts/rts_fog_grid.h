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

	static bool is_team(int p_team) { return p_team >= 0 && p_team < MAX_TEAMS; }
	bool is_inside(int p_x, int p_y) const { return p_x >= 0 && p_y >= 0 && p_x < width && p_y < height; }
	int get_index(int p_x, int p_y) const { return p_y * width + p_x; }

public:
	RtsFogGrid() :
			RtsFogGrid(1, 1) {}

	// A side is at least one cell and at most MAX_SIDE.
	RtsFogGrid(int p_width, int p_height) :
			width(CLAMP(p_width, 1, MAX_SIDE)), height(CLAMP(p_height, 1, MAX_SIDE)) {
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

	// Marks the cells within p_radius of p_center, clipped to the grid. A radius of zero marks the cell itself.
	// A team that does not exist is ignored.
	void reveal(int p_team, const Vector2i &p_center, float p_radius) {
		if (!is_team(p_team)) {
			return;
		}
		const float radius = Math::is_finite(p_radius) ? MAX(p_radius, 0.0f) : 0.0f;
		const int reach = int(Math::ceil(radius));
		const uint8_t bit = uint8_t(1 << p_team);
		for (int y = MAX(p_center.y - reach, 0); y <= MIN(p_center.y + reach, height - 1); y++) {
			for (int x = MAX(p_center.x - reach, 0); x <= MIN(p_center.x + reach, width - 1); x++) {
				const float dx = float(x - p_center.x);
				const float dy = float(y - p_center.y);
				if (dx * dx + dy * dy <= radius * radius) {
					visible[get_index(x, y)] |= bit;
					explored[get_index(x, y)] |= bit;
				}
			}
		}
	}

	bool is_visible(int p_team, int p_x, int p_y) const {
		return is_team(p_team) && is_inside(p_x, p_y) && (visible[get_index(p_x, p_y)] & (1 << p_team)) != 0;
	}

	bool is_explored(int p_team, int p_x, int p_y) const {
		return is_team(p_team) && is_inside(p_x, p_y) && (explored[get_index(p_x, p_y)] & (1 << p_team)) != 0;
	}

	// One pixel a cell with two channels: red is "seen now" and green is "seen once", each zero or 255. A team that
	// does not exist gets an image that is all zero.
	Ref<Image> get_image(int p_team) const {
		Vector<uint8_t> data;
		data.resize(width * height * 2);
		uint8_t *out = data.ptrw();
		for (int y = 0; y < height; y++) {
			for (int x = 0; x < width; x++) {
				const int i = get_index(x, y) * 2;
				out[i] = is_visible(p_team, x, y) ? 255 : 0;
				out[i + 1] = is_explored(p_team, x, y) ? 255 : 0;
			}
		}
		return Image::create_from_data(width, height, false, Image::FORMAT_RG8, data);
	}
};

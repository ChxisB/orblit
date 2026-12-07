/**************************************************************************/
/*  rts_placement.h                                                       */

#pragma once

#include "core/containers/local_vector.h"
#include "core/math/math_funcs.h"
#include "core/math/vector2.h"
#include "core/math/vector2i.h"
#include "core/math/vector3.h"

// The ground a structure can stand on, as a grid of cells that are free or taken. A footprint is a number of cells
// across and along, and its origin cell is the corner with the smallest x and z. The grid starts at in_origin on the
// ground plane, in world x and z.
class RtsPlacement {
public:
	static constexpr int MAX_SIDE = 2048;

private:
	int width = 1;
	int height = 1;
	float cell_size = 1.0f;
	Vector2 origin;
	LocalVector<uint8_t> taken;

	bool is_inside(int in_x_arg, int in_y_arg) const { return in_x_arg >= 0 && in_y_arg >= 0 && in_x_arg < width && in_y_arg < height; }

	void set_cells(const Vector2i &in_cell, const Vector2i &in_footprint, uint8_t in_value) {
		for (int y = MAX(in_cell.y, 0); y < MIN(in_cell.y + in_footprint.y, height); y++) {
			for (int x = MAX(in_cell.x, 0); x < MIN(in_cell.x + in_footprint.x, width); x++) {
				taken[y * width + x] = in_value;
			}
		}
	}

public:
	RtsPlacement() :
			RtsPlacement(1, 1, 1.0f, Vector2()) {}

	// A side is at least one cell and at most MAX_SIDE. A cell is at least a centimeter across.
	RtsPlacement(int in_width_arg, int in_height_arg, float in_cell_size, const Vector2 &in_origin) :
			width(CLAMP(in_width_arg, 1, MAX_SIDE)),
			height(CLAMP(in_height_arg, 1, MAX_SIDE)),
			cell_size(Math::is_finite(in_cell_size) ? MAX(in_cell_size, 0.01f) : 1.0f),
			origin(in_origin.is_finite() ? in_origin : Vector2()) {
		taken.resize_initialized(width * height);
	}

	// The origin cell that puts the footprint closest to a world spot, so the footprint is centered on the spot.
	Vector2i get_origin_cell(const Vector3 &in_world, const Vector2i &in_footprint) const {
		const float x = (in_world.x - origin.x) / cell_size - in_footprint.x * 0.5f;
		const float z = (in_world.z - origin.y) / cell_size - in_footprint.y * 0.5f;
		return Vector2i(int(Math::floor(x + 0.5f)), int(Math::floor(z + 0.5f)));
	}

	// The middle of the footprint on the ground. A single cell lands on the center of that cell.
	Vector3 get_center(const Vector2i &in_cell, const Vector2i &in_footprint) const {
		return Vector3(origin.x + (in_cell.x + in_footprint.x * 0.5f) * cell_size, 0, origin.y + (in_cell.y + in_footprint.y * 0.5f) * cell_size);
	}

	// Free and inside the map: every cell of the footprint is on the grid and none is taken. Footprints that only touch
	// do not overlap. A footprint with no cells does not fit.
	bool fits(const Vector2i &in_cell, const Vector2i &in_footprint) const {
		if (in_footprint.x <= 0 || in_footprint.y <= 0) {
			return false;
		}
		for (int y = in_cell.y; y < in_cell.y + in_footprint.y; y++) {
			for (int x = in_cell.x; x < in_cell.x + in_footprint.x; x++) {
				if (!is_inside(x, y) || taken[y * width + x] != 0) {
					return false;
				}
			}
		}
		return true;
	}

	// The ground under the footprint is no steeper than in_max_slope, an angle in radians. in_get_height gives the ground
	// height at a world x and z. It is read at the four corners, so a bump in the middle is not seen.
	template <typename GetHeight>
	bool is_level(const Vector2i &in_cell, const Vector2i &in_footprint, GetHeight &&in_get_height, float in_max_slope) const {
		const float x0 = origin.x + in_cell.x * cell_size;
		const float z0 = origin.y + in_cell.y * cell_size;
		const float x1 = x0 + in_footprint.x * cell_size;
		const float z1 = z0 + in_footprint.y * cell_size;
		const float heights[4] = { in_get_height(x0, z0), in_get_height(x1, z0), in_get_height(x0, z1), in_get_height(x1, z1) };
		float low = heights[0];
		float high = heights[0];
		for (const float h : heights) {
			low = MIN(low, h);
			high = MAX(high, h);
		}
		const float run = MAX(in_footprint.x, in_footprint.y) * cell_size;
		return high - low <= Math::tan(CLAMP(in_max_slope, 0.0f, 1.5f)) * run;
	}

	// Cells off the grid are skipped.
	void occupy(const Vector2i &in_cell, const Vector2i &in_footprint) { set_cells(in_cell, in_footprint, 1); }
	void release(const Vector2i &in_cell, const Vector2i &in_footprint) { set_cells(in_cell, in_footprint, 0); }
};

/**************************************************************************/
/*  rts_placement.h                                                       */

#pragma once

#include "core/containers/local_vector.h"
#include "core/math/math_funcs.h"
#include "core/math/vector2.h"
#include "core/math/vector2i.h"
#include "core/math/vector3.h"

// The ground a structure can stand on, as a grid of cells that are free or taken. A footprint is a number of cells
// across and along, and its origin cell is the corner with the smallest x and z. The grid starts at p_origin on the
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

	bool is_inside(int p_x, int p_y) const { return p_x >= 0 && p_y >= 0 && p_x < width && p_y < height; }

	void set_cells(const Vector2i &p_cell, const Vector2i &p_footprint, uint8_t p_value) {
		for (int y = MAX(p_cell.y, 0); y < MIN(p_cell.y + p_footprint.y, height); y++) {
			for (int x = MAX(p_cell.x, 0); x < MIN(p_cell.x + p_footprint.x, width); x++) {
				taken[y * width + x] = p_value;
			}
		}
	}

public:
	RtsPlacement() :
			RtsPlacement(1, 1, 1.0f, Vector2()) {}

	// A side is at least one cell and at most MAX_SIDE. A cell is at least a centimeter across.
	RtsPlacement(int p_width, int p_height, float p_cell_size, const Vector2 &p_origin) :
			width(CLAMP(p_width, 1, MAX_SIDE)),
			height(CLAMP(p_height, 1, MAX_SIDE)),
			cell_size(Math::is_finite(p_cell_size) ? MAX(p_cell_size, 0.01f) : 1.0f),
			origin(p_origin.is_finite() ? p_origin : Vector2()) {
		taken.resize_initialized(width * height);
	}

	// The origin cell that puts the footprint closest to a world spot, so the footprint is centered on the spot.
	Vector2i get_origin_cell(const Vector3 &p_world, const Vector2i &p_footprint) const {
		const float x = (p_world.x - origin.x) / cell_size - p_footprint.x * 0.5f;
		const float z = (p_world.z - origin.y) / cell_size - p_footprint.y * 0.5f;
		return Vector2i(int(Math::floor(x + 0.5f)), int(Math::floor(z + 0.5f)));
	}

	// The middle of the footprint on the ground. A single cell lands on the center of that cell.
	Vector3 get_center(const Vector2i &p_cell, const Vector2i &p_footprint) const {
		return Vector3(origin.x + (p_cell.x + p_footprint.x * 0.5f) * cell_size, 0, origin.y + (p_cell.y + p_footprint.y * 0.5f) * cell_size);
	}

	// Free and inside the map: every cell of the footprint is on the grid and none is taken. Footprints that only touch
	// do not overlap. A footprint with no cells does not fit.
	bool fits(const Vector2i &p_cell, const Vector2i &p_footprint) const {
		if (p_footprint.x <= 0 || p_footprint.y <= 0) {
			return false;
		}
		for (int y = p_cell.y; y < p_cell.y + p_footprint.y; y++) {
			for (int x = p_cell.x; x < p_cell.x + p_footprint.x; x++) {
				if (!is_inside(x, y) || taken[y * width + x] != 0) {
					return false;
				}
			}
		}
		return true;
	}

	// The ground under the footprint is no steeper than p_max_slope, an angle in radians. p_get_height gives the ground
	// height at a world x and z. It is read at the four corners, so a bump in the middle is not seen.
	template <typename GetHeight>
	bool is_level(const Vector2i &p_cell, const Vector2i &p_footprint, GetHeight &&p_get_height, float p_max_slope) const {
		const float x0 = origin.x + p_cell.x * cell_size;
		const float z0 = origin.y + p_cell.y * cell_size;
		const float x1 = x0 + p_footprint.x * cell_size;
		const float z1 = z0 + p_footprint.y * cell_size;
		const float heights[4] = { p_get_height(x0, z0), p_get_height(x1, z0), p_get_height(x0, z1), p_get_height(x1, z1) };
		float low = heights[0];
		float high = heights[0];
		for (const float h : heights) {
			low = MIN(low, h);
			high = MAX(high, h);
		}
		const float run = MAX(p_footprint.x, p_footprint.y) * cell_size;
		return high - low <= Math::tan(CLAMP(p_max_slope, 0.0f, 1.5f)) * run;
	}

	// Cells off the grid are skipped.
	void occupy(const Vector2i &p_cell, const Vector2i &p_footprint) { set_cells(p_cell, p_footprint, 1); }
	void release(const Vector2i &p_cell, const Vector2i &p_footprint) { set_cells(p_cell, p_footprint, 0); }
};

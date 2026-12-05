/**************************************************************************/
/*  voxel_lod.h                                                           */

#pragma once

#include "core/containers/local_vector.h"
#include "core/math/vector3i.h"

// A cell of a level of detail. Level 0 cells are chunks. A cell of level L is 2^L chunks wide and
// is meshed from samples 2^L voxels apart.
struct VoxelLodCell {
	Vector3i position;
	int level = 0;
};

// Cells from `first` to `last`, both included.
struct VoxelLodBox {
	Vector3i first;
	Vector3i last;

	bool contains(const Vector3i &p_cell) const {
		return p_cell.x >= first.x && p_cell.x <= last.x && p_cell.y >= first.y && p_cell.y <= last.y && p_cell.z >= first.z && p_cell.z <= last.z;
	}
	bool operator==(const VoxelLodBox &p_other) const { return first == p_other.first && last == p_other.last; }
};

// Nearest to the origin first, with the rest of the order fixed so that two runs visit cells in
// one order.
struct VoxelNearestFirst {
	bool operator()(const Vector3i &p_a, const Vector3i &p_b) const {
		if (p_a.length_squared() != p_b.length_squared()) {
			return p_a.length_squared() < p_b.length_squared();
		}
		if (p_a.y != p_b.y) {
			return p_a.y < p_b.y;
		}
		return p_a.z != p_b.z ? p_a.z < p_b.z : p_a.x < p_b.x;
	}
};

// Which level of detail draws which part of the world around a viewer. Level 0 draws a box of
// chunks. Each coarser level draws a box of cells twice as wide as the one before, minus the
// ground the finer level already draws, so every point is drawn once. A box that a coarser level
// builds on is rounded outward to whole pairs of cells, which lets a coarse cell be wholly inside
// the finer box or wholly outside it. Levels past level 0 use a radius and height of at least 2,
// which keeps each finer box inside the next coarser one.
class VoxelLod final {
public:
	static constexpr int MAX_LEVELS = 3;

private:
	static constexpr int MIN_COARSE_RADIUS = 2;

	int levels = 0;
	int radius = 1;
	int height = 1;
	Vector3i viewer;

	Vector3i get_viewer_cell(int p_level) const { return to_cell(viewer, p_level); }

public:
	// The cell of a level that holds a chunk. An arithmetic shift rounds toward minus infinity,
	// as a cell of negative chunks needs.
	static Vector3i to_cell(const Vector3i &p_chunk, int p_level) { return Vector3i(p_chunk.x >> p_level, p_chunk.y >> p_level, p_chunk.z >> p_level); }

	// `p_levels` is the number of levels past level 0. The radius and height are in cells.
	void configure(int p_levels, int p_radius, int p_height);
	void set_viewer(const Vector3i &p_chunk) { viewer = p_chunk; }
	int get_levels() const { return levels; }

	VoxelLodBox get_box(int p_level) const;
	// True when the level draws this cell.
	bool is_drawn(int p_level, const Vector3i &p_cell) const;
	// Every cell the level draws, nearest the viewer first.
	void collect(int p_level, LocalVector<Vector3i> &r_cells) const;
};

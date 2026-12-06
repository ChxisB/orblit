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

	bool contains(const Vector3i &in_cell) const {
		return in_cell.x >= first.x && in_cell.x <= last.x && in_cell.y >= first.y && in_cell.y <= last.y && in_cell.z >= first.z && in_cell.z <= last.z;
	}
	bool operator==(const VoxelLodBox &in_other) const { return first == in_other.first && last == in_other.last; }
};

// Nearest to the origin first, with the rest of the order fixed so that two runs visit cells in
// one order.
struct VoxelNearestFirst {
	bool operator()(const Vector3i &in_a_arg, const Vector3i &in_b_arg) const {
		if (in_a_arg.length_squared() != in_b_arg.length_squared()) {
			return in_a_arg.length_squared() < in_b_arg.length_squared();
		}
		if (in_a_arg.y != in_b_arg.y) {
			return in_a_arg.y < in_b_arg.y;
		}
		return in_a_arg.z != in_b_arg.z ? in_a_arg.z < in_b_arg.z : in_a_arg.x < in_b_arg.x;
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

	Vector3i get_viewer_cell(int in_level) const { return to_cell(viewer, in_level); }

public:
	// The cell of a level that holds a chunk. An arithmetic shift rounds toward minus infinity,
	// as a cell of negative chunks needs.
	static Vector3i to_cell(const Vector3i &in_chunk, int in_level) { return Vector3i(in_chunk.x >> in_level, in_chunk.y >> in_level, in_chunk.z >> in_level); }

	// `in_levels` is the number of levels past level 0. The radius and height are in cells.
	void configure(int in_levels, int in_radius, int in_height_arg);
	void set_viewer(const Vector3i &in_chunk) { viewer = in_chunk; }
	int get_levels() const { return levels; }

	VoxelLodBox get_box(int in_level) const;
	// True when the level draws this cell.
	bool is_drawn(int in_level, const Vector3i &in_cell) const;
	// Every cell the level draws, nearest the viewer first.
	void collect(int in_level, LocalVector<Vector3i> &out_cells) const;
};

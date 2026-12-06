/**************************************************************************/
/*  voxel_lod.cpp                                                         */

#include "voxel_lod.h"

#include "voxel_field.h"

void VoxelLod::configure(int in_levels, int in_radius, int in_height_arg) {
	levels = CLAMP(in_levels, 0, MAX_LEVELS);
	radius = MAX(in_radius, 1);
	height = MAX(in_height_arg, 1);
}

VoxelLodBox VoxelLod::get_box(int in_level) const {
	const int wide = in_level == 0 ? radius : MAX(radius, MIN_COARSE_RADIUS);
	const int high = in_level == 0 ? height : MAX(height, MIN_COARSE_RADIUS);
	const Vector3i center = get_viewer_cell(in_level);
	const Vector3i reach(wide, high, wide);
	VoxelLodBox box{ center - reach, center + reach };
	if (in_level < levels) {
		for (int axis = 0; axis < 3; axis++) {
			box.first[axis] &= ~1;
			box.last[axis] |= 1;
		}
	}
	return box;
}

bool VoxelLod::is_drawn(int in_level, const Vector3i &in_cell) const {
	if (!get_box(in_level).contains(in_cell)) {
		return false;
	}
	// The finer box is rounded to pairs, so the first of the eight cells inside this one decides.
	return in_level == 0 || !get_box(in_level - 1).contains(in_cell * 2);
}

void VoxelLod::collect(int in_level, LocalVector<Vector3i> &out_cells) const {
	out_cells.clear();
	const Vector3i center = get_viewer_cell(in_level);
	const VoxelLodBox box = get_box(in_level);
	VoxelField::for_each_in_range(box.first, box.last, [&](const Vector3i &in_cell) {
		if (is_drawn(in_level, in_cell)) {
			out_cells.push_back(in_cell - center);
		}
	});
	out_cells.sort_custom<VoxelNearestFirst>();
	for (Vector3i &cell : out_cells) {
		cell += center;
	}
}

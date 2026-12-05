/**************************************************************************/
/*  voxel_lod.cpp                                                         */

#include "voxel_lod.h"

#include "voxel_field.h"

void VoxelLod::configure(int p_levels, int p_radius, int p_height) {
	levels = CLAMP(p_levels, 0, MAX_LEVELS);
	radius = MAX(p_radius, 1);
	height = MAX(p_height, 1);
}

VoxelLodBox VoxelLod::get_box(int p_level) const {
	const int wide = p_level == 0 ? radius : MAX(radius, MIN_COARSE_RADIUS);
	const int high = p_level == 0 ? height : MAX(height, MIN_COARSE_RADIUS);
	const Vector3i center = get_viewer_cell(p_level);
	const Vector3i reach(wide, high, wide);
	VoxelLodBox box{ center - reach, center + reach };
	if (p_level < levels) {
		for (int axis = 0; axis < 3; axis++) {
			box.first[axis] &= ~1;
			box.last[axis] |= 1;
		}
	}
	return box;
}

bool VoxelLod::is_drawn(int p_level, const Vector3i &p_cell) const {
	if (!get_box(p_level).contains(p_cell)) {
		return false;
	}
	// The finer box is rounded to pairs, so the first of the eight cells inside this one decides.
	return p_level == 0 || !get_box(p_level - 1).contains(p_cell * 2);
}

void VoxelLod::collect(int p_level, LocalVector<Vector3i> &r_cells) const {
	r_cells.clear();
	const Vector3i center = get_viewer_cell(p_level);
	const VoxelLodBox box = get_box(p_level);
	VoxelField::for_each_in_range(box.first, box.last, [&](const Vector3i &p_cell) {
		if (is_drawn(p_level, p_cell)) {
			r_cells.push_back(p_cell - center);
		}
	});
	r_cells.sort_custom<VoxelNearestFirst>();
	for (Vector3i &cell : r_cells) {
		cell += center;
	}
}

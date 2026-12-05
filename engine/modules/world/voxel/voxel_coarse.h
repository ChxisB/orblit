/**************************************************************************/
/*  voxel_coarse.h                                                        */

#pragma once

#include "voxel_field.h"
#include "voxel_generator.h"
#include "voxel_lod.h"

// Samples for the mesh of a coarse cell. They come from the generator, so a coarse cell needs no
// chunk of its own, with the samples of any edited chunk in the field written over them so that
// an edit shows from far away.
class VoxelCoarse final {
	static bool has_edited_chunk(const VoxelField &p_field, const Vector3i &p_first_voxel, const Vector3i &p_last_voxel);
	static void write_edits(const VoxelField &p_field, const VoxelLodCell &p_cell, int16_t *r_padded);

public:
	// Fills the 18 cubed samples a mesher reads for the cell, one voxel before it and one after,
	// counted in steps of the cell's level.
	static void fill(const VoxelGenerator &p_generator, const VoxelField &p_field, const VoxelLodCell &p_cell, int16_t *r_padded);
};

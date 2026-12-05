/**************************************************************************/
/*  voxel_coarse.cpp                                                      */

#include "voxel_coarse.h"

namespace {
Vector3i get_origin(const VoxelLodCell &p_cell) {
	return p_cell.position * (VoxelChunk::SIZE << p_cell.level);
}
} //namespace

bool VoxelCoarse::has_edited_chunk(const VoxelField &p_field, const Vector3i &p_first_voxel, const Vector3i &p_last_voxel) {
	bool found = false;
	VoxelField::for_each_in_range(VoxelField::chunk_of(Vector3(p_first_voxel)), VoxelField::chunk_of(Vector3(p_last_voxel)), [&](const Vector3i &p_chunk) {
		const VoxelChunk *chunk = p_field.find_chunk(p_chunk);
		found = found || (chunk && chunk->is_edited());
	});
	return found;
}

void VoxelCoarse::write_edits(const VoxelField &p_field, const VoxelLodCell &p_cell, int16_t *r_padded) {
	constexpr int P = VoxelChunk::PADDED;
	const int step = 1 << p_cell.level;
	const Vector3i origin = get_origin(p_cell);
	for (int z = 0; z < P; z++) {
		for (int y = 0; y < P; y++) {
			for (int x = 0; x < P; x++) {
				const Vector3i voxel = origin + Vector3i(x - 1, y - 1, z - 1) * step;
				const Vector3i position = VoxelField::chunk_of(Vector3(voxel));
				const VoxelChunk *chunk = p_field.find_chunk(position);
				if (chunk && chunk->is_edited()) {
					const Vector3i at = voxel - position * VoxelChunk::SIZE;
					// Dividing every sample by the step keeps their ratios, which is all a mesher reads.
					r_padded[(z * P + y) * P + x] = int16_t(chunk->get(at.x, at.y, at.z) / step);
				}
			}
		}
	}
}

void VoxelCoarse::fill(const VoxelGenerator &p_generator, const VoxelField &p_field, const VoxelLodCell &p_cell, int16_t *r_padded) {
	const int step = 1 << p_cell.level;
	const Vector3i origin = get_origin(p_cell);
	p_generator.fill_padded(Vector3(origin), float(step), r_padded);
	const Vector3i before = origin - Vector3i(step, step, step);
	const Vector3i after = origin + Vector3i(VoxelChunk::SIZE, VoxelChunk::SIZE, VoxelChunk::SIZE) * step;
	if (has_edited_chunk(p_field, before, after)) {
		write_edits(p_field, p_cell, r_padded);
	}
}

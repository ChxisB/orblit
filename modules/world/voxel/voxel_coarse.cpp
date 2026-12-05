/**************************************************************************/
/*  voxel_coarse.cpp                                                      */

#include "voxel_coarse.h"

namespace {
Vector3i get_origin(const VoxelLodCell &in_cell) {
	return in_cell.position * (VoxelChunk::SIZE << in_cell.level);
}
} //namespace

bool VoxelCoarse::has_edited_chunk(const VoxelField &in_field, const Vector3i &in_first_voxel, const Vector3i &in_last_voxel) {
	bool found = false;
	VoxelField::for_each_in_range(VoxelField::chunk_of(Vector3(in_first_voxel)), VoxelField::chunk_of(Vector3(in_last_voxel)), [&](const Vector3i &in_chunk) {
		const VoxelChunk *chunk = in_field.find_chunk(in_chunk);
		found = found || (chunk && chunk->is_edited());
	});
	return found;
}

void VoxelCoarse::write_edits(const VoxelField &in_field, const VoxelLodCell &in_cell, int16_t *out_padded) {
	constexpr int P = VoxelChunk::PADDED;
	const int step = 1 << in_cell.level;
	const Vector3i origin = get_origin(in_cell);
	for (int z = 0; z < P; z++) {
		for (int y = 0; y < P; y++) {
			for (int x = 0; x < P; x++) {
				const Vector3i voxel = origin + Vector3i(x - 1, y - 1, z - 1) * step;
				const Vector3i position = VoxelField::chunk_of(Vector3(voxel));
				const VoxelChunk *chunk = in_field.find_chunk(position);
				if (chunk && chunk->is_edited()) {
					const Vector3i at = voxel - position * VoxelChunk::SIZE;
					// Dividing every sample by the step keeps their ratios, which is all a mesher reads.
					out_padded[(z * P + y) * P + x] = int16_t(chunk->get(at.x, at.y, at.z) / step);
				}
			}
		}
	}
}

void VoxelCoarse::fill(const VoxelGenerator &in_generator, const VoxelField &in_field, const VoxelLodCell &in_cell, int16_t *out_padded) {
	const int step = 1 << in_cell.level;
	const Vector3i origin = get_origin(in_cell);
	in_generator.fill_padded(Vector3(origin), float(step), out_padded);
	const Vector3i before = origin - Vector3i(step, step, step);
	const Vector3i after = origin + Vector3i(VoxelChunk::SIZE, VoxelChunk::SIZE, VoxelChunk::SIZE) * step;
	if (has_edited_chunk(in_field, before, after)) {
		write_edits(in_field, in_cell, out_padded);
	}
}

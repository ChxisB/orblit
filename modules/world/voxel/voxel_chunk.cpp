/**************************************************************************/
/*  voxel_chunk.cpp                                                       */

#include "voxel_chunk.h"

#include "core/math/math_funcs.h"

int16_t VoxelChunk::encode(float p_voxels) {
	if (Math::is_nan(p_voxels)) {
		return AIR;
	}
	return (int16_t)CLAMP(Math::round(p_voxels * FIXED_ONE), (float)ROCK, (float)AIR);
}

int16_t VoxelChunk::get(int p_x, int p_y, int p_z) const {
	DEV_ASSERT(p_x >= 0 && p_x < SIZE && p_y >= 0 && p_y < SIZE && p_z >= 0 && p_z < SIZE);
	return get_at(index(p_x, p_y, p_z));
}

void VoxelChunk::set(int p_x, int p_y, int p_z, int16_t p_value) {
	DEV_ASSERT(p_x >= 0 && p_x < SIZE && p_y >= 0 && p_y < SIZE && p_z >= 0 && p_z < SIZE);
	set_at(index(p_x, p_y, p_z), p_value);
}

int16_t VoxelChunk::get_at(int p_index) const {
	DEV_ASSERT(p_index >= 0 && p_index < COUNT);
	return samples.is_empty() ? uniform : samples[p_index];
}

void VoxelChunk::set_at(int p_index, int16_t p_value) {
	DEV_ASSERT(p_index >= 0 && p_index < COUNT);
	if (samples.is_empty()) {
		if (p_value == uniform) {
			return;
		}
		samples.resize(COUNT);
		for (int i = 0; i < COUNT; i++) {
			samples[i] = uniform;
		}
	}
	samples[p_index] = p_value;
}

void VoxelChunk::fill(int16_t p_value) {
	samples.reset();
	uniform = p_value;
}

void VoxelChunk::collapse() {
	if (samples.is_empty()) {
		return;
	}
	const int16_t first = samples[0];
	for (int i = 1; i < COUNT; i++) {
		if (samples[i] != first) {
			return;
		}
	}
	fill(first);
}

void VoxelChunk::swap(VoxelChunk &r_other) {
	SWAP(samples, r_other.samples);
	SWAP(uniform, r_other.uniform);
	SWAP(edited, r_other.edited);
}

bool VoxelChunk::operator==(const VoxelChunk &p_other) const {
	if (is_uniform() && p_other.is_uniform()) {
		return uniform == p_other.uniform;
	}
	for (int i = 0; i < COUNT; i++) {
		if (get_at(i) != p_other.get_at(i)) {
			return false;
		}
	}
	return true;
}

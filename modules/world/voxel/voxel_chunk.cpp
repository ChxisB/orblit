/**************************************************************************/
/*  voxel_chunk.cpp                                                       */

#include "voxel_chunk.h"

#include "core/math/math_funcs.h"

int16_t VoxelChunk::encode(float in_voxels) {
	if (Math::is_nan(in_voxels)) {
		return AIR;
	}
	return (int16_t)CLAMP(Math::round(in_voxels * FIXED_ONE), (float)ROCK, (float)AIR);
}

int16_t VoxelChunk::get(int in_x_arg, int in_y_arg, int in_z) const {
	ASSERT_IN_DEV_BUILD(in_x_arg >= 0 && in_x_arg < SIZE && in_y_arg >= 0 && in_y_arg < SIZE && in_z >= 0 && in_z < SIZE);
	return get_at(index(in_x_arg, in_y_arg, in_z));
}

void VoxelChunk::set(int in_x_arg, int in_y_arg, int in_z, int16_t in_value) {
	ASSERT_IN_DEV_BUILD(in_x_arg >= 0 && in_x_arg < SIZE && in_y_arg >= 0 && in_y_arg < SIZE && in_z >= 0 && in_z < SIZE);
	set_at(index(in_x_arg, in_y_arg, in_z), in_value);
}

int16_t VoxelChunk::get_at(int in_index) const {
	ASSERT_IN_DEV_BUILD(in_index >= 0 && in_index < COUNT);
	return samples.is_empty() ? uniform : samples[in_index];
}

void VoxelChunk::set_at(int in_index, int16_t in_value) {
	ASSERT_IN_DEV_BUILD(in_index >= 0 && in_index < COUNT);
	if (samples.is_empty()) {
		if (in_value == uniform) {
			return;
		}
		samples.resize(COUNT);
		for (int i = 0; i < COUNT; i++) {
			samples[i] = uniform;
		}
	}
	samples[in_index] = in_value;
}

void VoxelChunk::fill(int16_t in_value) {
	samples.reset();
	uniform = in_value;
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

void VoxelChunk::swap(VoxelChunk &out_other) {
	SWAP(samples, out_other.samples);
	SWAP(uniform, out_other.uniform);
	SWAP(edited, out_other.edited);
}

bool VoxelChunk::operator==(const VoxelChunk &in_other) const {
	if (is_uniform() && in_other.is_uniform()) {
		return uniform == in_other.uniform;
	}
	for (int i = 0; i < COUNT; i++) {
		if (get_at(i) != in_other.get_at(i)) {
			return false;
		}
	}
	return true;
}

/**************************************************************************/
/*  voxel_chunk.h                                                         */

#pragma once

#include "core/containers/local_vector.h"

// One 16 cubed block of a signed distance field. A sample is a fixed point distance to the
// surface in voxels, negative inside the ground. A block whose samples are all equal keeps one
// value and no array, so sky and solid rock cost a few bytes. Distances clamp at 128 voxels.
class VoxelChunk {
public:
	static constexpr int SIZE = 16;
	static constexpr int COUNT = SIZE * SIZE * SIZE;
	// A mesher reads one sample before and one after the block on every axis.
	static constexpr int PADDED = SIZE + 2;
	static constexpr int16_t AIR = 32767;
	static constexpr int16_t ROCK = -32767;
	static constexpr float FIXED_ONE = 256.0f;

	static int16_t encode(float in_voxels);
	static float decode(int16_t in_value) { return in_value / FIXED_ONE; }
	static int index(int in_x_arg, int in_y_arg, int in_z) { return (in_z * SIZE + in_y_arg) * SIZE + in_x_arg; }

private:
	LocalVector<int16_t> samples; // Empty means every sample equals `uniform`.
	int16_t uniform = AIR;
	bool edited = false;

public:
	int16_t get(int in_x_arg, int in_y_arg, int in_z) const;
	void set(int in_x_arg, int in_y_arg, int in_z, int16_t in_value);
	// By position in the block, in the order of `index`, for code that visits every sample.
	int16_t get_at(int in_index) const;
	void set_at(int in_index, int16_t in_value);
	void fill(int16_t in_value);
	void collapse();
	void swap(VoxelChunk &out_other);

	bool is_uniform() const { return samples.is_empty(); }
	bool is_edited() const { return edited; }
	void set_edited(bool in_edited) { edited = in_edited; }
	uint64_t get_byte_count() const { return sizeof(VoxelChunk) + uint64_t(samples.size()) * sizeof(int16_t); }
	bool operator==(const VoxelChunk &in_other) const;
};

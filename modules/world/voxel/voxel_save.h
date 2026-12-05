/**************************************************************************/
/*  voxel_save.h                                                          */

#pragma once

#include "voxel_field.h"

#include "core/containers/vector.h"
#include "core/error/error_list.h"

// The edits of a terrain as bytes. Only chunks a brush changed are written, because the
// generator makes the rest again from the seed. Values are little endian. A reader checks every
// length against the bytes it has before it allocates, and gives back nothing when any part is
// wrong, so a bad file never leaves a half loaded field.
class VoxelSave {
public:
	static constexpr uint32_t MAGIC = 0x584F564F; // "OVOX" as little endian bytes.
	static constexpr uint32_t VERSION = 1;

	static Vector<uint8_t> encode(const VoxelField &in_field);
	// Fills `out_chunks` and returns OK, or leaves it empty and returns the reason.
	static Error decode(const Vector<uint8_t> &in_bytes_arg, VoxelEdit &out_chunks);
};

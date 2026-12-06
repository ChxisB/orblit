/**************************************************************************/
/*  voxel_field.h                                                         */

#pragma once

#include "voxel_chunk.h"
#include "voxel_shape.h"

#include "core/containers/hash_map.h"
#include "core/math/vector3i.h"

// The chunks a brush changed, as they were before. Swapping them with the field brings the old
// field back, and swapping again redoes the edit. `first` to `last` are the chunks whose meshes
// read a changed sample.
struct VoxelEdit {
	struct Entry {
		Vector3i position;
		VoxelChunk chunk;
	};
	LocalVector<Entry> entries;
	Vector3i first;
	Vector3i last;
};

// Chunks of one terrain, found by chunk coordinate. A voxel coordinate is a chunk coordinate
// times 16 plus the offset in the chunk.
class VoxelField {
public:
	enum EditMode {
		ADD,
		CARVE,
	};
	// A brush changes samples within this many voxels of its bounds. Beyond that the sign of a
	// sample cannot change.
	static constexpr int EDIT_MARGIN = 2;
	// A voxel coordinate must be below this, so that it converts to an integer and to a chunk
	// without overflow. A point that is not a number is never in range.
	static constexpr float COORDINATE_LIMIT = 1.0e8f;

private:
	HashMap<Vector3i, VoxelChunk> chunks;

	static Vector3i to_chunk(const Vector3 &in_voxel);
	bool apply_to_chunk(const Vector3i &in_position, const VoxelShape &in_shape, EditMode in_mode, VoxelChunk &out_before);

public:
	static Vector3i chunk_of(const Vector3 &in_voxel) { return to_chunk(in_voxel); }
	static bool is_in_range(const Vector3 &in_voxel) {
		return Math::abs(in_voxel.x) < COORDINATE_LIMIT && Math::abs(in_voxel.y) < COORDINATE_LIMIT && Math::abs(in_voxel.z) < COORDINATE_LIMIT;
	}
	// Calls `in_visit` with every chunk coordinate from `in_first` to `in_last`, both included.
	template <typename Visit>
	static void for_each_in_range(const Vector3i &in_first, const Vector3i &in_last, Visit &&in_visit) {
		for (int z = in_first.z; z <= in_last.z; z++) {
			for (int y = in_first.y; y <= in_last.y; y++) {
				for (int x = in_first.x; x <= in_last.x; x++) {
					in_visit(Vector3i(x, y, z));
				}
			}
		}
	}
	static void get_edit_range(const AABB &in_bounds_arg, Vector3i &out_first, Vector3i &out_last);
	static void get_mesh_range(const AABB &in_bounds_arg, Vector3i &out_first, Vector3i &out_last);

	bool has_chunk(const Vector3i &in_position) const { return chunks.has(in_position); }
	const VoxelChunk *find_chunk(const Vector3i &in_position) const;
	void put_chunk(const Vector3i &in_position, VoxelChunk &&in_chunk);
	void remove_chunk(const Vector3i &in_position) { chunks.erase(in_position); }
	const HashMap<Vector3i, VoxelChunk> &get_chunks() const { return chunks; }
	int get_chunk_count() const { return chunks.size(); }
	int count_edited_chunks() const;
	uint64_t get_byte_count() const;

	// True when the chunk and the 26 around it are loaded, which a mesh needs.
	bool has_neighbours(const Vector3i &in_position) const;
	// Copies the 18 cubed samples a mesh reads. The neighbors must be loaded.
	void copy_padded(const Vector3i &in_position, int16_t *out_out) const;
	// The distance in voxels at a point, blended from the eight samples around it. NaN when one
	// of their chunks is not loaded.
	float get_distance(const Vector3 &in_voxel) const;

	// Changes the chunks the shape reaches that are loaded. Returns the old chunks.
	VoxelEdit edit(const VoxelShape &in_shape, EditMode in_mode);
	void swap_edit(VoxelEdit &out_edit);
};

/**************************************************************************/
/*  voxel_field.cpp                                                       */

#include "voxel_field.h"

Vector3i VoxelField::to_chunk(const Vector3 &in_voxel) {
	return Vector3i(Math::floor(in_voxel.x / VoxelChunk::SIZE), Math::floor(in_voxel.y / VoxelChunk::SIZE), Math::floor(in_voxel.z / VoxelChunk::SIZE));
}

void VoxelField::get_edit_range(const AABB &in_bounds_arg, Vector3i &out_first, Vector3i &out_last) {
	const Vector3 margin(EDIT_MARGIN, EDIT_MARGIN, EDIT_MARGIN);
	out_first = to_chunk(in_bounds_arg.position - margin);
	out_last = to_chunk(in_bounds_arg.get_end() + margin);
}

void VoxelField::get_mesh_range(const AABB &in_bounds_arg, Vector3i &out_first, Vector3i &out_last) {
	// A mesh reads one sample past each face of its chunk, so a changed sample on a border also
	// changes the mesh of the chunk next to it.
	const Vector3 margin(EDIT_MARGIN + 1, EDIT_MARGIN + 1, EDIT_MARGIN + 1);
	out_first = to_chunk(in_bounds_arg.position - margin);
	out_last = to_chunk(in_bounds_arg.get_end() + margin);
}

const VoxelChunk *VoxelField::find_chunk(const Vector3i &in_position) const {
	const HashMap<Vector3i, VoxelChunk>::ConstIterator it = chunks.find(in_position);
	return it == chunks.end() ? nullptr : &it->value;
}

void VoxelField::put_chunk(const Vector3i &in_position, VoxelChunk &&in_chunk) {
	chunks[in_position].swap(in_chunk);
}

int VoxelField::count_edited_chunks() const {
	int count = 0;
	for (const KeyValue<Vector3i, VoxelChunk> &kv : chunks) {
		count += kv.value.is_edited() ? 1 : 0;
	}
	return count;
}

uint64_t VoxelField::get_byte_count() const {
	uint64_t bytes = 0;
	for (const KeyValue<Vector3i, VoxelChunk> &kv : chunks) {
		bytes += kv.value.get_byte_count();
	}
	return bytes;
}

bool VoxelField::has_neighbours(const Vector3i &in_position) const {
	for (int z = -1; z <= 1; z++) {
		for (int y = -1; y <= 1; y++) {
			for (int x = -1; x <= 1; x++) {
				if (!chunks.has(in_position + Vector3i(x, y, z))) {
					return false;
				}
			}
		}
	}
	return true;
}

// The chunk of the 3 by 3 by 3 block around a chunk, and the offset in it, for a padded index.
static int padded_chunk(int in_index) {
	return (in_index + VoxelChunk::SIZE - 1) / VoxelChunk::SIZE;
}

static int padded_local(int in_index) {
	return (in_index + VoxelChunk::SIZE - 1) % VoxelChunk::SIZE;
}

void VoxelField::copy_padded(const Vector3i &in_position, int16_t *out_out) const {
	const VoxelChunk *around[27];
	for (int i = 0; i < 27; i++) {
		around[i] = find_chunk(in_position + Vector3i(i % 3 - 1, (i / 3) % 3 - 1, i / 9 - 1));
	}
	constexpr int P = VoxelChunk::PADDED;
	for (int z = 0; z < P; z++) {
		for (int y = 0; y < P; y++) {
			for (int x = 0; x < P; x++) {
				const VoxelChunk *chunk = around[(padded_chunk(z) * 3 + padded_chunk(y)) * 3 + padded_chunk(x)];
				out_out[(z * P + y) * P + x] = chunk ? chunk->get(padded_local(x), padded_local(y), padded_local(z)) : VoxelChunk::AIR;
			}
		}
	}
}

float VoxelField::get_distance(const Vector3 &in_voxel) const {
	if (!is_in_range(in_voxel)) {
		return Math::NaN;
	}
	const Vector3 base = in_voxel.floor();
	const Vector3 t = in_voxel - base;
	float corners[8];
	for (int i = 0; i < 8; i++) {
		const Vector3 voxel = base + Vector3(i & 1, (i >> 1) & 1, (i >> 2) & 1);
		const VoxelChunk *chunk = find_chunk(to_chunk(voxel));
		if (!chunk) {
			return Math::NaN;
		}
		const Vector3 local = voxel - Vector3(to_chunk(voxel)) * VoxelChunk::SIZE;
		corners[i] = VoxelChunk::decode(chunk->get(local.x, local.y, local.z));
	}
	// The weights are floats so the call matches the float overload when real_t is double.
	const float tx = t.x;
	const float ty = t.y;
	const float tz = t.z;
	const float x00 = Math::lerp(corners[0], corners[1], tx);
	const float x10 = Math::lerp(corners[2], corners[3], tx);
	const float x01 = Math::lerp(corners[4], corners[5], tx);
	const float x11 = Math::lerp(corners[6], corners[7], tx);
	return Math::lerp(Math::lerp(x00, x10, ty), Math::lerp(x01, x11, ty), tz);
}

bool VoxelField::apply_to_chunk(const Vector3i &in_position, const VoxelShape &in_shape, EditMode in_mode, VoxelChunk &out_before) {
	HashMap<Vector3i, VoxelChunk>::Iterator it = chunks.find(in_position);
	if (it == chunks.end()) {
		return false;
	}
	VoxelChunk &chunk = it->value;
	out_before = chunk;
	constexpr int S = VoxelChunk::SIZE;
	const Vector3 origin = Vector3(in_position) * S;
	bool changed = false;
	for (int i = 0; i < VoxelChunk::COUNT; i++) {
		const int16_t shape = VoxelChunk::encode(in_shape.distance(origin + Vector3(i % S, (i / S) % S, i / (S * S))));
		const int16_t old = chunk.get_at(i);
		const int16_t next = in_mode == ADD ? MIN(old, shape) : MAX(old, (int16_t)-shape);
		if (next != old) {
			chunk.set_at(i, next);
			changed = true;
		}
	}
	chunk.collapse();
	chunk.set_edited(chunk.is_edited() || changed);
	return changed;
}

VoxelEdit VoxelField::edit(const VoxelShape &in_shape, EditMode in_mode) {
	VoxelEdit result;
	const AABB bounds = in_shape.get_bounds();
	Vector3i first;
	Vector3i last;
	get_edit_range(bounds, first, last);
	get_mesh_range(bounds, result.first, result.last);
	for_each_in_range(first, last, [&](const Vector3i &in_position) {
		VoxelEdit::Entry entry;
		entry.position = in_position;
		if (apply_to_chunk(in_position, in_shape, in_mode, entry.chunk)) {
			result.entries.push_back(std::move(entry));
		}
	});
	return result;
}

void VoxelField::swap_edit(VoxelEdit &out_edit) {
	for (VoxelEdit::Entry &entry : out_edit.entries) {
		HashMap<Vector3i, VoxelChunk>::Iterator it = chunks.find(entry.position);
		if (it != chunks.end()) {
			it->value.swap(entry.chunk);
		}
	}
}

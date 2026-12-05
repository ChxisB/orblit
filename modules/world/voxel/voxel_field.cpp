/**************************************************************************/
/*  voxel_field.cpp                                                       */

#include "voxel_field.h"

Vector3i VoxelField::to_chunk(const Vector3 &p_voxel) {
	return Vector3i(Math::floor(p_voxel.x / VoxelChunk::SIZE), Math::floor(p_voxel.y / VoxelChunk::SIZE), Math::floor(p_voxel.z / VoxelChunk::SIZE));
}

void VoxelField::get_edit_range(const AABB &p_bounds, Vector3i &r_first, Vector3i &r_last) {
	const Vector3 margin(EDIT_MARGIN, EDIT_MARGIN, EDIT_MARGIN);
	r_first = to_chunk(p_bounds.position - margin);
	r_last = to_chunk(p_bounds.get_end() + margin);
}

void VoxelField::get_mesh_range(const AABB &p_bounds, Vector3i &r_first, Vector3i &r_last) {
	// A mesh reads one sample past each face of its chunk, so a changed sample on a border also
	// changes the mesh of the chunk next to it.
	const Vector3 margin(EDIT_MARGIN + 1, EDIT_MARGIN + 1, EDIT_MARGIN + 1);
	r_first = to_chunk(p_bounds.position - margin);
	r_last = to_chunk(p_bounds.get_end() + margin);
}

const VoxelChunk *VoxelField::find_chunk(const Vector3i &p_position) const {
	const HashMap<Vector3i, VoxelChunk>::ConstIterator it = chunks.find(p_position);
	return it == chunks.end() ? nullptr : &it->value;
}

void VoxelField::put_chunk(const Vector3i &p_position, VoxelChunk &&p_chunk) {
	chunks[p_position].swap(p_chunk);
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

bool VoxelField::has_neighbours(const Vector3i &p_position) const {
	for (int z = -1; z <= 1; z++) {
		for (int y = -1; y <= 1; y++) {
			for (int x = -1; x <= 1; x++) {
				if (!chunks.has(p_position + Vector3i(x, y, z))) {
					return false;
				}
			}
		}
	}
	return true;
}

// The chunk of the 3 by 3 by 3 block around a chunk, and the offset in it, for a padded index.
static int padded_chunk(int p_index) {
	return (p_index + VoxelChunk::SIZE - 1) / VoxelChunk::SIZE;
}

static int padded_local(int p_index) {
	return (p_index + VoxelChunk::SIZE - 1) % VoxelChunk::SIZE;
}

void VoxelField::copy_padded(const Vector3i &p_position, int16_t *r_out) const {
	const VoxelChunk *around[27];
	for (int i = 0; i < 27; i++) {
		around[i] = find_chunk(p_position + Vector3i(i % 3 - 1, (i / 3) % 3 - 1, i / 9 - 1));
	}
	constexpr int P = VoxelChunk::PADDED;
	for (int z = 0; z < P; z++) {
		for (int y = 0; y < P; y++) {
			for (int x = 0; x < P; x++) {
				const VoxelChunk *chunk = around[(padded_chunk(z) * 3 + padded_chunk(y)) * 3 + padded_chunk(x)];
				r_out[(z * P + y) * P + x] = chunk ? chunk->get(padded_local(x), padded_local(y), padded_local(z)) : VoxelChunk::AIR;
			}
		}
	}
}

float VoxelField::get_distance(const Vector3 &p_voxel) const {
	if (!is_in_range(p_voxel)) {
		return Math::NaN;
	}
	const Vector3 base = p_voxel.floor();
	const Vector3 t = p_voxel - base;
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

bool VoxelField::apply_to_chunk(const Vector3i &p_position, const VoxelShape &p_shape, EditMode p_mode, VoxelChunk &r_before) {
	HashMap<Vector3i, VoxelChunk>::Iterator it = chunks.find(p_position);
	if (it == chunks.end()) {
		return false;
	}
	VoxelChunk &chunk = it->value;
	r_before = chunk;
	constexpr int S = VoxelChunk::SIZE;
	const Vector3 origin = Vector3(p_position) * S;
	bool changed = false;
	for (int i = 0; i < VoxelChunk::COUNT; i++) {
		const int16_t shape = VoxelChunk::encode(p_shape.distance(origin + Vector3(i % S, (i / S) % S, i / (S * S))));
		const int16_t old = chunk.get_at(i);
		const int16_t next = p_mode == ADD ? MIN(old, shape) : MAX(old, (int16_t)-shape);
		if (next != old) {
			chunk.set_at(i, next);
			changed = true;
		}
	}
	chunk.collapse();
	chunk.set_edited(chunk.is_edited() || changed);
	return changed;
}

VoxelEdit VoxelField::edit(const VoxelShape &p_shape, EditMode p_mode) {
	VoxelEdit result;
	const AABB bounds = p_shape.get_bounds();
	Vector3i first;
	Vector3i last;
	get_edit_range(bounds, first, last);
	get_mesh_range(bounds, result.first, result.last);
	for_each_in_range(first, last, [&](const Vector3i &p_position) {
		VoxelEdit::Entry entry;
		entry.position = p_position;
		if (apply_to_chunk(p_position, p_shape, p_mode, entry.chunk)) {
			result.entries.push_back(std::move(entry));
		}
	});
	return result;
}

void VoxelField::swap_edit(VoxelEdit &r_edit) {
	for (VoxelEdit::Entry &entry : r_edit.entries) {
		HashMap<Vector3i, VoxelChunk>::Iterator it = chunks.find(entry.position);
		if (it != chunks.end()) {
			it->value.swap(entry.chunk);
		}
	}
}

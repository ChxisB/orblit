/**************************************************************************/
/*  voxel_save.cpp                                                        */

#include "voxel_save.h"

#include "core/io/marshalls.h"

namespace {

constexpr int HEADER_BYTES = 16;
constexpr int ENTRY_HEAD_BYTES = 15; // Position, a flag byte and one sample.
constexpr uint8_t FLAG_UNIFORM = 1;

void append_u32(Vector<uint8_t> &r_bytes, uint32_t p_value) {
	const int at = r_bytes.size();
	r_bytes.resize(at + 4);
	encode_uint32(p_value, r_bytes.ptrw() + at);
}

void append_u16(Vector<uint8_t> &r_bytes, uint16_t p_value) {
	const int at = r_bytes.size();
	r_bytes.resize(at + 2);
	encode_uint16(p_value, r_bytes.ptrw() + at);
}

void append_entry(Vector<uint8_t> &r_bytes, const Vector3i &p_position, const VoxelChunk &p_chunk) {
	append_u32(r_bytes, (uint32_t)p_position.x);
	append_u32(r_bytes, (uint32_t)p_position.y);
	append_u32(r_bytes, (uint32_t)p_position.z);
	r_bytes.push_back(p_chunk.is_uniform() ? FLAG_UNIFORM : 0);
	if (p_chunk.is_uniform()) {
		append_u16(r_bytes, (uint16_t)p_chunk.get_at(0));
		return;
	}
	const int at = r_bytes.size();
	r_bytes.resize(at + VoxelChunk::COUNT * 2);
	uint8_t *out = r_bytes.ptrw() + at;
	for (int i = 0; i < VoxelChunk::COUNT; i++) {
		encode_uint16((uint16_t)p_chunk.get_at(i), out + i * 2);
	}
}

// Reads one entry at `r_at`. Returns false when the bytes end early.
bool read_entry(const Vector<uint8_t> &p_bytes, int &r_at, VoxelEdit::Entry &r_entry) {
	const uint8_t *data = p_bytes.ptr();
	if (p_bytes.size() - r_at < ENTRY_HEAD_BYTES) {
		return false;
	}
	r_entry.position = Vector3i((int32_t)decode_uint32(data + r_at), (int32_t)decode_uint32(data + r_at + 4), (int32_t)decode_uint32(data + r_at + 8));
	const bool uniform = (data[r_at + 12] & FLAG_UNIFORM) != 0;
	r_at += 13;
	if (uniform) {
		r_entry.chunk.fill((int16_t)decode_uint16(data + r_at));
		r_at += 2;
	} else {
		if (p_bytes.size() - r_at < VoxelChunk::COUNT * 2) {
			return false;
		}
		for (int i = 0; i < VoxelChunk::COUNT; i++) {
			r_entry.chunk.set_at(i, (int16_t)decode_uint16(data + r_at + i * 2));
		}
		r_at += VoxelChunk::COUNT * 2;
	}
	r_entry.chunk.set_edited(true);
	return true;
}

} // namespace

Vector<uint8_t> VoxelSave::encode(const VoxelField &p_field) {
	Vector<uint8_t> bytes;
	append_u32(bytes, MAGIC);
	append_u32(bytes, VERSION);
	append_u32(bytes, VoxelChunk::SIZE);
	append_u32(bytes, p_field.count_edited_chunks());
	for (const KeyValue<Vector3i, VoxelChunk> &kv : p_field.get_chunks()) {
		if (kv.value.is_edited()) {
			append_entry(bytes, kv.key, kv.value);
		}
	}
	return bytes;
}

Error VoxelSave::decode(const Vector<uint8_t> &p_bytes, VoxelEdit &r_chunks) {
	r_chunks.entries.clear();
	if (p_bytes.size() < HEADER_BYTES) {
		return ERR_FILE_CORRUPT;
	}
	const uint8_t *data = p_bytes.ptr();
	if (decode_uint32(data) != MAGIC) {
		return ERR_FILE_UNRECOGNIZED;
	}
	if (decode_uint32(data + 4) != VERSION || decode_uint32(data + 8) != (uint32_t)VoxelChunk::SIZE) {
		return ERR_FILE_UNRECOGNIZED;
	}
	const uint32_t count = decode_uint32(data + 12);
	// Each entry takes at least ENTRY_HEAD_BYTES, so a larger count cannot be true.
	if (count > (uint32_t)(p_bytes.size() - HEADER_BYTES) / ENTRY_HEAD_BYTES) {
		return ERR_FILE_CORRUPT;
	}
	int at = HEADER_BYTES;
	for (uint32_t i = 0; i < count; i++) {
		VoxelEdit::Entry entry;
		if (!read_entry(p_bytes, at, entry)) {
			r_chunks.entries.clear();
			return ERR_FILE_CORRUPT;
		}
		r_chunks.entries.push_back(std::move(entry));
	}
	if (at != p_bytes.size()) {
		r_chunks.entries.clear();
		return ERR_FILE_CORRUPT;
	}
	return OK;
}

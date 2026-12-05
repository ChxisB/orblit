/**************************************************************************/
/*  voxel_save.cpp                                                        */

#include "voxel_save.h"

#include "core/io/marshalls.h"

namespace {

constexpr int HEADER_BYTES = 16;
constexpr int ENTRY_HEAD_BYTES = 15; // Position, a flag byte and one sample.
constexpr uint8_t FLAG_UNIFORM = 1;

void append_u32(Vector<uint8_t> &out_bytes_arg, uint32_t in_value) {
	const int at = out_bytes_arg.size();
	out_bytes_arg.resize(at + 4);
	encode_uint32(in_value, out_bytes_arg.ptrw() + at);
}

void append_u16(Vector<uint8_t> &out_bytes_arg, uint16_t in_value) {
	const int at = out_bytes_arg.size();
	out_bytes_arg.resize(at + 2);
	encode_uint16(in_value, out_bytes_arg.ptrw() + at);
}

void append_entry(Vector<uint8_t> &out_bytes_arg, const Vector3i &in_position, const VoxelChunk &in_chunk) {
	append_u32(out_bytes_arg, (uint32_t)in_position.x);
	append_u32(out_bytes_arg, (uint32_t)in_position.y);
	append_u32(out_bytes_arg, (uint32_t)in_position.z);
	out_bytes_arg.push_back(in_chunk.is_uniform() ? FLAG_UNIFORM : 0);
	if (in_chunk.is_uniform()) {
		append_u16(out_bytes_arg, (uint16_t)in_chunk.get_at(0));
		return;
	}
	const int at = out_bytes_arg.size();
	out_bytes_arg.resize(at + VoxelChunk::COUNT * 2);
	uint8_t *out = out_bytes_arg.ptrw() + at;
	for (int i = 0; i < VoxelChunk::COUNT; i++) {
		encode_uint16((uint16_t)in_chunk.get_at(i), out + i * 2);
	}
}

// Reads one entry at `out_at`. Returns false when the bytes end early.
bool read_entry(const Vector<uint8_t> &in_bytes_arg, int &out_at, VoxelEdit::Entry &out_entry) {
	const uint8_t *data = in_bytes_arg.ptr();
	if (in_bytes_arg.size() - out_at < ENTRY_HEAD_BYTES) {
		return false;
	}
	out_entry.position = Vector3i((int32_t)decode_uint32(data + out_at), (int32_t)decode_uint32(data + out_at + 4), (int32_t)decode_uint32(data + out_at + 8));
	const bool uniform = (data[out_at + 12] & FLAG_UNIFORM) != 0;
	out_at += 13;
	if (uniform) {
		out_entry.chunk.fill((int16_t)decode_uint16(data + out_at));
		out_at += 2;
	} else {
		if (in_bytes_arg.size() - out_at < VoxelChunk::COUNT * 2) {
			return false;
		}
		for (int i = 0; i < VoxelChunk::COUNT; i++) {
			out_entry.chunk.set_at(i, (int16_t)decode_uint16(data + out_at + i * 2));
		}
		out_at += VoxelChunk::COUNT * 2;
	}
	out_entry.chunk.set_edited(true);
	return true;
}

} // namespace

Vector<uint8_t> VoxelSave::encode(const VoxelField &in_field) {
	Vector<uint8_t> bytes;
	append_u32(bytes, MAGIC);
	append_u32(bytes, VERSION);
	append_u32(bytes, VoxelChunk::SIZE);
	append_u32(bytes, in_field.count_edited_chunks());
	for (const KeyValue<Vector3i, VoxelChunk> &kv : in_field.get_chunks()) {
		if (kv.value.is_edited()) {
			append_entry(bytes, kv.key, kv.value);
		}
	}
	return bytes;
}

Error VoxelSave::decode(const Vector<uint8_t> &in_bytes_arg, VoxelEdit &out_chunks) {
	out_chunks.entries.clear();
	if (in_bytes_arg.size() < HEADER_BYTES) {
		return ERR_FILE_CORRUPT;
	}
	const uint8_t *data = in_bytes_arg.ptr();
	if (decode_uint32(data) != MAGIC) {
		return ERR_FILE_UNRECOGNIZED;
	}
	if (decode_uint32(data + 4) != VERSION || decode_uint32(data + 8) != (uint32_t)VoxelChunk::SIZE) {
		return ERR_FILE_UNRECOGNIZED;
	}
	const uint32_t count = decode_uint32(data + 12);
	// Each entry takes at least ENTRY_HEAD_BYTES, so a larger count cannot be true.
	if (count > (uint32_t)(in_bytes_arg.size() - HEADER_BYTES) / ENTRY_HEAD_BYTES) {
		return ERR_FILE_CORRUPT;
	}
	int at = HEADER_BYTES;
	for (uint32_t i = 0; i < count; i++) {
		VoxelEdit::Entry entry;
		if (!read_entry(in_bytes_arg, at, entry)) {
			out_chunks.entries.clear();
			return ERR_FILE_CORRUPT;
		}
		out_chunks.entries.push_back(std::move(entry));
	}
	if (at != in_bytes_arg.size()) {
		out_chunks.entries.clear();
		return ERR_FILE_CORRUPT;
	}
	return OK;
}

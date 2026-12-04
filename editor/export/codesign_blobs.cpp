/**************************************************************************/
/*  codesign_blobs.cpp                                                    */

#include "codesign_blobs.h"

#include "core/crypto/crypto_core.h"
#include "core/io/plist.h"

static constexpr int HEADER_SIZE = 88; // The code directory's fixed fields.
static constexpr int SPECIAL_SLOTS = 7;
static constexpr uint64_t PAGE_SIZE_BITS = 12;

static int _digest_size(CodeSignHash in_kind) {
	return in_kind == CodeSignHash::SHA1 ? 20 : 32;
}

PackedByteArray codesign_hash(const uint8_t *in_data, uint64_t in_length, CodeSignHash in_kind) {
	PackedByteArray digest;
	digest.resize(_digest_size(in_kind));
	if (in_kind == CodeSignHash::SHA1) {
		CryptoCore::sha1(in_data, in_length, digest.ptrw());
	} else {
		CryptoCore::sha256(in_data, in_length, digest.ptrw());
	}
	return digest;
}

PackedByteArray codesign_hash(const PackedByteArray &in_bytes, CodeSignHash in_kind) {
	return codesign_hash(in_bytes.ptr(), in_bytes.size(), in_kind);
}

// Reads in blocks, so a large game pack does not have to fit in memory.
template <typename Context>
static PackedByteArray _digest_file(const Ref<FileAccess> &in_file, int in_size) {
	Context context;
	context.start();
	uint8_t block[4096];
	uint64_t length = 0;
	do {
		length = in_file->get_buffer(block, sizeof(block));
		if (length > 0) {
			context.update(block, length);
		}
	} while (length == sizeof(block));

	PackedByteArray digest;
	digest.resize(in_size);
	context.finish(digest.ptrw());
	return digest;
}

PackedByteArray codesign_hash_file(const String &in_path, CodeSignHash in_kind) {
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ);
	RETURN_VALUE_IF_MSG(file.is_null(), PackedByteArray(), vformat("CodeSign: Can't open file: \"%s\".", in_path));
	if (in_kind == CodeSignHash::SHA1) {
		return _digest_file<CryptoCore::SHA1Context>(file, _digest_size(in_kind));
	}
	return _digest_file<CryptoCore::SHA256Context>(file, _digest_size(in_kind));
}

static void _put_be32(PackedByteArray &r_bytes, int in_at, uint32_t in_value) {
	uint8_t *out = r_bytes.ptrw() + in_at;
	for (int i = 0; i < 4; i++) {
		out[i] = (in_value >> (24 - 8 * i)) & 0xFF;
	}
}

static void _put_be64(PackedByteArray &r_bytes, int in_at, uint64_t in_value) {
	_put_be32(r_bytes, in_at, uint32_t(in_value >> 32));
	_put_be32(r_bytes, in_at + 4, uint32_t(in_value));
}

static void _append_be32(PackedByteArray &r_bytes, uint32_t in_value) {
	const int at = r_bytes.size();
	r_bytes.resize(at + 4);
	_put_be32(r_bytes, at, in_value);
}

// Every blob starts with its magic number and its total length.
static CodeSignBlob _wrap(CodeSignSlot in_slot, uint32_t in_magic, const PackedByteArray &in_payload) {
	CodeSignBlob blob;
	blob.slot = in_slot;
	_append_be32(blob.bytes, in_magic);
	_append_be32(blob.bytes, in_payload.size() + 8);
	blob.bytes.append_array(in_payload);
	return blob;
}

CodeSignBlob codesign_empty_requirements() {
	return _wrap(CodeSignSlot::REQUIREMENTS, 0xfade0c01, { 0, 0, 0, 0 }); // A set of no requirements.
}

CodeSignBlob codesign_text_entitlements(const String &in_entitlements) {
	const CharString utf8 = in_entitlements.utf8();
	PackedByteArray payload;
	payload.resize(utf8.length());
	memcpy(payload.ptrw(), utf8.ptr(), utf8.length());
	return _wrap(CodeSignSlot::ENTITLEMENTS, 0xfade7171, payload);
}

CodeSignBlob codesign_der_entitlements(const String &in_entitlements) {
	const PList plist = PList(in_entitlements);
	return _wrap(CodeSignSlot::DER_ENTITLEMENTS, 0xfade7172, plist.save_asn1());
}

CodeSignBlob codesign_empty_signature() {
	return _wrap(CodeSignSlot::SIGNATURE, 0xfade0b01, PackedByteArray());
}

PackedByteArray codesign_super_blob(const Vector<CodeSignBlob> &in_blobs) {
	uint32_t offset = 12 + in_blobs.size() * 8;
	uint32_t total = offset;
	for (const CodeSignBlob &blob : in_blobs) {
		total += blob.bytes.size();
	}

	PackedByteArray out;
	_append_be32(out, 0xfade0cc0);
	_append_be32(out, total);
	_append_be32(out, in_blobs.size());
	for (const CodeSignBlob &blob : in_blobs) {
		_append_be32(out, uint32_t(blob.slot));
		_append_be32(out, offset);
		offset += blob.bytes.size();
	}
	for (const CodeSignBlob &blob : in_blobs) {
		out.append_array(blob.bytes);
	}
	return out;
}

CodeSignDirectory::CodeSignDirectory(CodeSignHash in_kind, const CharString &in_identifier, uint64_t in_exe_limit, uint64_t in_code_limit) {
	kind = in_kind;
	hash_size = _digest_size(in_kind);
	const uint64_t page = uint64_t(1) << PAGE_SIZE_BITS;
	code_slots = int(in_code_limit / page) + (in_code_limit % page > 0 ? 1 : 0);

	const int identifier_offset = 8 + HEADER_SIZE;
	const int identifier_size = in_identifier.size();
	hash_offset = identifier_offset + identifier_size + SPECIAL_SLOTS * hash_size;
	const int total = hash_offset + code_slots * hash_size;

	bytes.resize_initialized(total);
	const struct {
		int at;
		uint32_t value;
	} fields[] = {
		{ 0, 0xfade0c02 }, // Magic number.
		{ 4, uint32_t(total) },
		{ 8, 0x20500 }, // Version.
		{ 12, 0x10002 }, // Flags: ad hoc, hardened runtime.
		{ 16, uint32_t(hash_offset) },
		{ 20, uint32_t(identifier_offset) },
		{ 24, SPECIAL_SLOTS },
		{ 28, uint32_t(code_slots) },
		{ 88, (11 << 16) + (3 << 8) }, // Runtime version 11.3.0.
	};
	for (const auto &field : fields) {
		_put_be32(bytes, field.at, field.value);
	}
	// A code limit past 32 bits goes in the wide field, and the narrow one stays zero.
	if (in_code_limit >= UINT32_MAX) {
		_put_be64(bytes, 56, in_code_limit);
	} else {
		_put_be32(bytes, 32, uint32_t(in_code_limit));
	}
	bytes.write[36] = hash_size;
	bytes.write[37] = in_kind == CodeSignHash::SHA1 ? 1 : 2;
	bytes.write[39] = PAGE_SIZE_BITS;
	_put_be64(bytes, 72, in_exe_limit); // Size of the executable segment.
	_put_be64(bytes, 80, 1); // The segment holds the main binary.
	memcpy(bytes.ptrw() + identifier_offset, in_identifier.get_data(), identifier_size);
}

void CodeSignDirectory::set_special(CodeSignSpecialSlot in_slot, const PackedByteArray &in_hash) {
	if (in_hash.size() != hash_size) {
		return;
	}
	memcpy(bytes.ptrw() + hash_offset + int(in_slot) * hash_size, in_hash.ptr(), hash_size);
}

void CodeSignDirectory::set_page(int in_page, const uint8_t *in_data, uint64_t in_length) {
	RETURN_IF_BAD_INDEX(in_page, code_slots);
	const PackedByteArray digest = codesign_hash(in_data, in_length, kind);
	memcpy(bytes.ptrw() + hash_offset + in_page * hash_size, digest.ptr(), hash_size);
}

/**************************************************************************/
/*  codesign_blobs.h                                                      */

#pragma once

// The pieces of a code signature. A signature is a "super blob": an index, then the
// blobs it lists. Every number in it is big endian, as the kernel reads it.

#include "core/containers/vector.h"
#include "core/io/file_access.h"
#include "core/variant/variant.h"

enum class CodeSignHash {
	SHA1,
	SHA256,
};

// The slots of the super blob index. Both code directories use slot zero.
enum class CodeSignSlot : uint32_t {
	CODE_DIRECTORY = 0x00000,
	REQUIREMENTS = 0x00002,
	ENTITLEMENTS = 0x00005,
	DER_ENTITLEMENTS = 0x00007,
	SIGNATURE = 0x10000,
};

struct CodeSignBlob {
	CodeSignSlot slot = CodeSignSlot::CODE_DIRECTORY;
	PackedByteArray bytes;
};

[[nodiscard]] PackedByteArray codesign_hash(const uint8_t *in_data, uint64_t in_length, CodeSignHash in_kind);
[[nodiscard]] PackedByteArray codesign_hash(const PackedByteArray &in_bytes, CodeSignHash in_kind);
// Empty when the file cannot be opened.
[[nodiscard]] PackedByteArray codesign_hash_file(const String &in_path, CodeSignHash in_kind);

[[nodiscard]] CodeSignBlob codesign_empty_requirements();
[[nodiscard]] CodeSignBlob codesign_text_entitlements(const String &in_entitlements);
// The same entitlements in ASN.1, which newer systems read.
[[nodiscard]] CodeSignBlob codesign_der_entitlements(const String &in_entitlements);
// An ad hoc signature has an empty signature blob.
[[nodiscard]] CodeSignBlob codesign_empty_signature();

[[nodiscard]] PackedByteArray codesign_super_blob(const Vector<CodeSignBlob> &in_blobs);

// The hashes of the other signed parts. The values are the directory's negative slots.
enum class CodeSignSpecialSlot {
	INFO_PLIST = -1,
	REQUIREMENTS = -2,
	RESOURCES = -3,
	ENTITLEMENTS = -5,
	DER_ENTITLEMENTS = -7,
};

// The code directory: one hash for every page of the executable, plus the special slots.
class CodeSignDirectory {
	PackedByteArray bytes;
	CodeSignHash kind = CodeSignHash::SHA1;
	int hash_size = 0;
	int hash_offset = 0; // Where slot zero starts. The special slots come before it.
	int code_slots = 0;

public:
	CodeSignDirectory(CodeSignHash in_kind, const CharString &in_identifier, uint64_t in_exe_limit, uint64_t in_code_limit);

	// Writes nothing when the hash is empty, so a missing part leaves its slot zeroed.
	void set_special(CodeSignSpecialSlot in_slot, const PackedByteArray &in_hash);
	void set_page(int in_page, const uint8_t *in_data, uint64_t in_length);

	[[nodiscard]] CodeSignHash get_kind() const { return kind; }
	[[nodiscard]] CodeSignBlob get_blob() const { return { CodeSignSlot::CODE_DIRECTORY, bytes }; }
};

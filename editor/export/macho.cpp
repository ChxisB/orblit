/**************************************************************************/
/*  macho.cpp                                                             */

#include "macho.h"

#include "core/crypto/crypto_core.h"
#include "core/io/file_access_packed_byte_array.h"

// The magic numbers as read in little endian order. A swapped one marks a big endian file.
static constexpr uint32_t MAGIC_32 = 0xfeedface;
static constexpr uint32_t MAGIC_32_SWAPPED = 0xcefaedfe;
static constexpr uint32_t MAGIC_64 = 0xfeedfacf;
static constexpr uint32_t MAGIC_64_SWAPPED = 0xcffaedfe;

// The code signature is always big endian.
static constexpr uint32_t SIGNATURE_MAGIC = 0xfade0cc0;
static constexpr uint32_t CODE_DIRECTORY_MAGIC = 0xfade0c02;
static constexpr uint32_t REQUIREMENTS_MAGIC = 0xfade0c01;
static constexpr uint32_t CODE_DIRECTORY_SLOT = 0;
static constexpr uint32_t LINKER_SIGNED_FLAG = 0x20000;

// Offsets in the file header.
static constexpr uint64_t CPU_TYPE_AT = 4;
static constexpr uint64_t CPU_SUBTYPE_AT = 8;
static constexpr uint64_t FILE_TYPE_AT = 12;
static constexpr uint64_t COMMAND_COUNT_AT = 16;
static constexpr uint64_t COMMAND_BYTES_AT = 20;

// The load command that points at the signature is four words long.
static constexpr uint32_t SIGNATURE_COMMAND_SIZE = 16;

// Where the fields of a segment command sit, counted from the start of the command.
struct SegmentLayout {
	bool is_wide; // Addresses and sizes take 64 bits.
	uint32_t min_align;
	uint64_t vm_size_at;
	uint64_t file_offset_at;
	uint64_t file_size_at;
	uint64_t section_count_at;
	uint64_t size; // The first section follows.
	uint64_t section_size;
	uint64_t text_offset_at; // In a section. The alignment follows it.
};

static constexpr SegmentLayout SEGMENT_32 = { false, 2, 28, 32, 36, 48, 56, 68, 40 };
static constexpr SegmentLayout SEGMENT_64 = { true, 3, 32, 40, 48, 64, 72, 80, 48 };
static constexpr uint64_t SEGMENT_NAME_AT = 8;
static constexpr uint64_t VM_ADDRESS_AT = 24;

// Bytes past the end read as zero, so a truncated file cannot put stray memory in a result.
static void _read_at(const Ref<FileAccess> &in_file, uint64_t in_at, uint8_t *r_bytes, uint64_t in_length) {
	memset(r_bytes, 0, in_length);
	if (in_at < in_file->get_length()) {
		in_file->seek(in_at);
		in_file->get_buffer(r_bytes, in_length);
	}
}

static uint32_t _little_word(const Ref<FileAccess> &in_file, uint64_t in_at) {
	uint8_t bytes[4];
	_read_at(in_file, in_at, bytes, 4);
	return uint32_t(bytes[0]) | (uint32_t(bytes[1]) << 8) | (uint32_t(bytes[2]) << 16) | (uint32_t(bytes[3]) << 24);
}

static uint32_t _big_word(const Ref<FileAccess> &in_file, uint64_t in_at) {
	return BSWAP32(_little_word(in_file, in_at));
}

static bool _is_magic(uint32_t in_magic) {
	return in_magic == MAGIC_32 || in_magic == MAGIC_32_SWAPPED || in_magic == MAGIC_64 || in_magic == MAGIC_64_SWAPPED;
}

// Names are 16 bytes, padded with zeros.
static bool _is_named(const Ref<FileAccess> &in_file, uint64_t in_at, const char *in_name) {
	uint8_t name[16];
	_read_at(in_file, in_at, name, 16);
	return strncmp((const char *)name, in_name, 16) == 0;
}

// A universal binary aligns each of its parts to 32 KiB at most.
static constexpr uint32_t MAX_ALIGN = 15;

// The alignment a segment's address shows, as a power of two.
static uint32_t _address_alignment(uint64_t in_address, uint32_t in_min) {
	if (in_address == 0) {
		return MAX_ALIGN;
	}
	uint32_t power = 0;
	while (((in_address >> power) & 1) == 0) {
		power++;
	}
	return CLAMP(power, in_min, MAX_ALIGN);
}

// A header field as stored, for a header that starts at the read position. 0 when the
// file is not Mach-O.
static uint32_t _header_field(const Ref<FileAccess> &in_file, uint64_t in_field_at) {
	RETURN_VALUE_IF(in_file.is_null(), 0);
	const uint64_t start = in_file->get_position();
	RETURN_VALUE_IF_MSG(!_is_magic(_little_word(in_file, start)), 0, vformat("MachO: File is not a valid MachO binary: \"%s\".", in_file->get_path()));
	return _little_word(in_file, start + in_field_at);
}

static Ref<FileAccess> _wrap(const PackedByteArray &in_buffer) {
	Ref<FileAccessPackedByteArray> file;
	file.instantiate();
	file->open_custom(in_buffer);
	return file;
}

static Ref<FileAccess> _open_for_reading(const String &in_path) {
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ);
	RETURN_VALUE_IF_MSG(file.is_null(), file, vformat("MachO: Can't open file: \"%s\".", in_path));
	return file;
}

bool MachO::is_macho(const Ref<FileAccess> &in_file) {
	RETURN_VALUE_IF(in_file.is_null(), false);
	return _is_magic(_little_word(in_file, in_file->get_position()));
}

bool MachO::is_macho(const String &in_path) {
	const Ref<FileAccess> file = _open_for_reading(in_path);
	return file.is_valid() && is_macho(file);
}

bool MachO::is_macho(const PackedByteArray &in_buffer) {
	return is_macho(_wrap(in_buffer));
}

uint32_t MachO::get_filetype(const Ref<FileAccess> &in_file) {
	return _header_field(in_file, FILE_TYPE_AT);
}

uint32_t MachO::get_filetype(const String &in_path) {
	const Ref<FileAccess> file = _open_for_reading(in_path);
	return file.is_valid() ? get_filetype(file) : 0;
}

uint32_t MachO::get_filetype(const PackedByteArray &in_buffer) {
	return get_filetype(_wrap(in_buffer));
}

uint32_t MachO::get_cputype(const Ref<FileAccess> &in_file) {
	return _header_field(in_file, CPU_TYPE_AT);
}

uint32_t MachO::get_cputype(const String &in_path) {
	const Ref<FileAccess> file = _open_for_reading(in_path);
	return file.is_valid() ? get_cputype(file) : 0;
}

uint32_t MachO::get_cputype(const PackedByteArray &in_buffer) {
	return get_cputype(_wrap(in_buffer));
}

String MachO::arch_name(uint32_t in_arch) {
	static const struct {
		uint32_t type;
		const char *name;
	} NAMES[] = {
		{ CPU_TYPE_64BIT | CPU_TYPE_X86, "x86_64" },
		{ CPU_TYPE_64BIT | CPU_TYPE_ARM, "arm64" },
		{ CPU_TYPE_64BIT | CPU_TYPE_PPC, "ppc64" },
		{ CPU_TYPE_64BIT | CPU_TYPE_RISCV, "rv64" },
		{ CPU_TYPE_X86, "x86_32" },
		{ CPU_TYPE_ARM, "arm32" },
		{ CPU_TYPE_PPC, "ppc32" },
		{ CPU_TYPE_RISCV, "rv32" },
	};
	for (const auto &entry : NAMES) {
		if (entry.type == in_arch) {
			return entry.name;
		}
	}
	return "unknown";
}

uint32_t MachO::_word(uint64_t in_at) const {
	const uint32_t value = _little_word(file, in_at);
	return is_swapped ? BSWAP32(value) : value;
}

uint64_t MachO::_address(uint64_t in_at, bool in_is_wide) const {
	if (!in_is_wide) {
		return _word(in_at);
	}
	// The two halves of a big endian number are stored high first.
	const uint64_t first = _word(in_at);
	const uint64_t second = _word(in_at + 4);
	return is_swapped ? (first << 32) | second : (second << 32) | first;
}

void MachO::_store_word(uint64_t in_at, uint32_t in_value) {
	file->seek(in_at);
	file->store_32(is_swapped ? BSWAP32(in_value) : in_value);
}

void MachO::_store_address(uint64_t in_at, uint64_t in_value, bool in_is_wide) {
	if (!in_is_wide) {
		_store_word(in_at, in_value);
		return;
	}
	file->seek(in_at);
	file->store_64(is_swapped ? BSWAP64(in_value) : in_value);
}

void MachO::_read_text_sections(uint64_t in_at, const SegmentLayout &in_layout) {
	const uint32_t count = _word(in_at + in_layout.section_count_at);
	uint64_t section = in_at + in_layout.size;
	// Sections past the end read as empty, so a damaged count cannot stall the reader.
	for (uint32_t i = 0; i < count && section < file->get_length(); i++, section += in_layout.section_size) {
		const bool is_code = _is_named(file, section, "__text");
		if (is_code) {
			text_start = MIN(text_start, uint64_t(_word(section + in_layout.text_offset_at)));
		}
		// A 32 bit file takes every section's alignment, a 64 bit one only the code's.
		if (is_code || !in_layout.is_wide) {
			align = MAX(align, MIN(_word(section + in_layout.text_offset_at + 4), MAX_ALIGN));
		}
	}
}

void MachO::_read_segment(uint64_t in_at, const SegmentLayout &in_layout) {
	align = MAX(align, _address_alignment(_address(in_at + VM_ADDRESS_AT, in_layout.is_wide), in_layout.min_align));
	if (_is_named(file, in_at + SEGMENT_NAME_AT, "__TEXT")) {
		text_size = MAX(text_size, _address(in_at + in_layout.vm_size_at, in_layout.is_wide));
		_read_text_sections(in_at, in_layout);
	} else if (_is_named(file, in_at + SEGMENT_NAME_AT, "__LINKEDIT")) {
		link_edit_command = in_at;
	}
}

void MachO::_read_commands(uint64_t in_at, uint32_t in_count) {
	uint64_t at = in_at;
	for (uint32_t i = 0; i < in_count; i++) {
		// Past the end every command reads the same, so one is enough.
		if (at >= file->get_length()) {
			commands_end = at;
			return;
		}
		const uint32_t command = _word(at);
		const uint32_t size = _word(at + 4);
		if (command == LC_SEGMENT) {
			_read_segment(at, SEGMENT_32);
		} else if (command == LC_SEGMENT_64) {
			_read_segment(at, SEGMENT_64);
		} else if (command == LC_CODE_SIGNATURE) {
			signature_command = at;
		}
		at += size;
		commands_end = at;
		if (size == 0) {
			return;
		}
	}
}

bool MachO::open_file(const Ref<FileAccess> &in_file) {
	RETURN_VALUE_IF(in_file.is_null(), false);
	file = in_file;

	const uint64_t start = file->get_position();
	const uint32_t magic = _little_word(file, start);
	is_swapped = magic == MAGIC_32_SWAPPED || magic == MAGIC_64_SWAPPED;
	RETURN_VALUE_IF_MSG(!_is_magic(magic), false, vformat("MachO: File is not a valid MachO binary: \"%s\".", file->get_path()));

	cpu_type = _word(start + CPU_TYPE_AT);
	cpu_subtype = _word(start + CPU_SUBTYPE_AT);
	align = 0;
	text_start = std::numeric_limits<uint64_t>::max();
	text_size = 0;
	commands_end = 0;
	link_edit_command = 0;
	signature_command = 0;

	const bool is_64 = magic == MAGIC_64 || magic == MAGIC_64_SWAPPED;
	_read_commands(start + (is_64 ? 32 : 28), _word(start + COMMAND_COUNT_AT));

	RETURN_VALUE_IF_MSG(text_size == 0 || commands_end == 0, false, vformat("MachO: No load commands or executable code found: \"%s\".", file->get_path()));
	// Signing writes where these point, so a damaged one would grow the file without limit.
	const bool is_signature_cut = signature_command != 0 && start + get_signature_offset() + get_signature_size() > file->get_length();
	RETURN_VALUE_IF_MSG(commands_end > file->get_length() || is_signature_cut, false, vformat("MachO: A load command ends past the file: \"%s\".", file->get_path()));
	return true;
}

bool MachO::open_file(const String &in_path) {
	const Ref<FileAccess> opened = FileAccess::open(in_path, FileAccess::READ_WRITE);
	RETURN_VALUE_IF_MSG(opened.is_null(), false, vformat("MachO: Can't open file: \"%s\".", in_path));
	return open_file(opened);
}

bool MachO::open_buffer(const PackedByteArray &in_buffer) {
	return open_file(_wrap(in_buffer));
}

uint64_t MachO::get_exe_base() const {
	RETURN_VALUE_IF_MSG(file.is_null(), 0, "MachO: File not opened.");
	return text_start;
}

uint64_t MachO::get_exe_limit() const {
	RETURN_VALUE_IF_MSG(file.is_null(), 0, "MachO: File not opened.");
	return text_size;
}

int32_t MachO::get_align() const {
	RETURN_VALUE_IF_MSG(file.is_null(), 0, "MachO: File not opened.");
	return align;
}

uint32_t MachO::get_cputype() const {
	RETURN_VALUE_IF_MSG(file.is_null(), 0, "MachO: File not opened.");
	return cpu_type;
}

uint32_t MachO::get_cpusubtype() const {
	RETURN_VALUE_IF_MSG(file.is_null(), 0, "MachO: File not opened.");
	return cpu_subtype;
}

uint64_t MachO::get_size() const {
	RETURN_VALUE_IF_MSG(file.is_null(), 0, "MachO: File not opened.");
	return file->get_length();
}

Ref<FileAccess> MachO::get_file() const {
	return file;
}

uint64_t MachO::get_signature_offset() const {
	RETURN_VALUE_IF_MSG(file.is_null(), 0, "MachO: File not opened.");
	RETURN_VALUE_IF_MSG(signature_command == 0, 0, "MachO: No signature load command.");
	return _word(signature_command + 8);
}

uint64_t MachO::get_signature_size() const {
	RETURN_VALUE_IF_MSG(file.is_null(), 0, "MachO: File not opened.");
	RETURN_VALUE_IF_MSG(signature_command == 0, 0, "MachO: No signature load command.");
	return _word(signature_command + 12);
}

uint64_t MachO::get_code_limit() const {
	RETURN_VALUE_IF_MSG(file.is_null(), 0, "MachO: File not opened.");
	if (signature_command != 0) {
		return get_signature_offset();
	}
	// An unsigned file gets its signature at the next 16 byte boundary, always past the end.
	return file->get_length() + 16 - file->get_length() % 16;
}

// The signature is a table of blobs, each with a slot number. Returns the position of the
// first one that in_matches accepts, or 0.
template <typename Matches>
uint64_t MachO::_find_blob(Matches in_matches) const {
	if (signature_command == 0) {
		return 0;
	}
	const uint64_t base = get_signature_offset();
	if (_big_word(file, base) != SIGNATURE_MAGIC) {
		return 0;
	}
	const uint32_t count = _big_word(file, base + 8);
	uint64_t entry = base + 12;
	for (uint32_t i = 0; i < count && entry < file->get_length(); i++, entry += 8) {
		const uint64_t blob = base + _big_word(file, entry + 4);
		if (in_matches(_big_word(file, entry), blob)) {
			return blob;
		}
	}
	return 0;
}

bool MachO::is_signed() const {
	RETURN_VALUE_IF_MSG(file.is_null(), false, "MachO: File not opened.");
	const uint64_t directory = _find_blob([](uint32_t in_slot, uint64_t) { return in_slot == CODE_DIRECTORY_SLOT; });
	// The linker's own signature does not count.
	return directory != 0 && !(_big_word(file, directory + 12) & LINKER_SIGNED_FLAG);
}

// The whole blob at in_at. Empty when it claims to be longer than the file.
PackedByteArray MachO::_blob(uint64_t in_at) const {
	PackedByteArray blob;
	const uint32_t size = _big_word(file, in_at + 4);
	RETURN_VALUE_IF_MSG(size > file->get_length(), blob, "MachO: Signature blob is longer than the file.");
	blob.resize(size);
	_read_at(file, in_at, blob.ptrw(), size);
	return blob;
}

// The first code directory that hashes with the given size and type.
PackedByteArray MachO::_code_directory(uint8_t in_hash_size, uint8_t in_hash_type) const {
	RETURN_VALUE_IF_MSG(file.is_null(), PackedByteArray(), "MachO: File not opened.");
	const uint64_t at = _find_blob([&](uint32_t, uint64_t in_blob) {
		if (_big_word(file, in_blob) != CODE_DIRECTORY_MAGIC) {
			return false;
		}
		uint8_t hash[2];
		_read_at(file, in_blob + 36, hash, 2);
		return hash[0] == in_hash_size && hash[1] == in_hash_type;
	});
	return at == 0 ? PackedByteArray() : _blob(at);
}

PackedByteArray MachO::get_cdhash_sha1() const {
	const PackedByteArray directory = _code_directory(20, 1);
	PackedByteArray hash;
	if (!directory.is_empty()) {
		hash.resize(20);
		CryptoCore::sha1(directory.ptr(), directory.size(), hash.ptrw());
	}
	return hash;
}

PackedByteArray MachO::get_cdhash_sha256() const {
	const PackedByteArray directory = _code_directory(32, 2);
	PackedByteArray hash;
	if (!directory.is_empty()) {
		hash.resize(32);
		CryptoCore::sha256(directory.ptr(), directory.size(), hash.ptrw());
	}
	return hash;
}

PackedByteArray MachO::get_requirements() const {
	RETURN_VALUE_IF_MSG(file.is_null(), PackedByteArray(), "MachO: File not opened.");
	const uint64_t at = _find_blob([&](uint32_t, uint64_t in_blob) { return _big_word(file, in_blob) == REQUIREMENTS_MAGIC; });
	return at == 0 ? PackedByteArray() : _blob(at);
}

// Adds an empty signature command in the gap between the commands and the code.
bool MachO::_add_signature_command() {
	if (signature_command != 0) {
		return true;
	}
	RETURN_VALUE_IF_MSG(commands_end == 0 || commands_end + SIGNATURE_COMMAND_SIZE > text_start, false, "MachO: Can't allocate signature load command, please use \"codesign_allocate\" utility first.");

	signature_command = commands_end;
	_store_word(signature_command, LC_CODE_SIGNATURE);
	_store_word(signature_command + 4, SIGNATURE_COMMAND_SIZE);
	// Read the length here: the two words above can grow a file that ends early.
	_store_word(signature_command + 8, file->get_length() + 16 - file->get_length() % 16);
	_store_word(signature_command + 12, 0);

	const uint32_t count = _word(COMMAND_COUNT_AT) + 1;
	const uint32_t bytes = _word(COMMAND_BYTES_AT) + SIGNATURE_COMMAND_SIZE;
	_store_word(COMMAND_COUNT_AT, count);
	_store_word(COMMAND_BYTES_AT, bytes);
	commands_end += SIGNATURE_COMMAND_SIZE;
	return true;
}

// Grows the __LINKEDIT segment so that it ends where the signature ends.
bool MachO::_extend_link_edit(uint64_t in_end) {
	const uint32_t command = _word(link_edit_command);
	RETURN_VALUE_IF_MSG(command != LC_SEGMENT && command != LC_SEGMENT_64, false, "MachO: Invalid __LINKEDIT segment type.");
	const SegmentLayout &layout = command == LC_SEGMENT ? SEGMENT_32 : SEGMENT_64;

	const uint64_t size = in_end - _address(link_edit_command + layout.file_offset_at, layout.is_wide);
	_store_address(link_edit_command + layout.vm_size_at, size + 4096 - size % 4096, layout.is_wide);
	_store_address(link_edit_command + layout.file_size_at, size, layout.is_wide);
	return true;
}

void MachO::_clear(uint64_t in_at, uint64_t in_length) {
	file->seek(in_at);
	for (uint64_t i = 0; i < in_length; i++) {
		file->store_8(0);
	}
}

bool MachO::set_signature_size(uint64_t in_size) {
	RETURN_VALUE_IF_MSG(file.is_null(), false, "MachO: File not opened.");
	RETURN_VALUE_IF_MSG(link_edit_command == 0, false, "MachO: No __LINKEDIT segment found.");
	const bool has_command = _add_signature_command();
	RETURN_VALUE_IF_MSG(!has_command, false, "MachO: Can't allocate signature load command.");

	const uint64_t old_size = get_signature_size();
	const uint64_t new_size = in_size + 16384 - in_size % 16384;
	// A signature that still fits only has its space cleared.
	if (new_size <= old_size) {
		_clear(get_signature_offset(), old_size);
		return true;
	}

	_store_word(signature_command + 12, new_size);
	if (!_extend_link_edit(get_signature_offset() + new_size)) {
		return false;
	}
	_clear(get_signature_offset(), new_size);
	return true;
}

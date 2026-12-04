/**************************************************************************/
/*  macho.h                                                               */

#pragma once

// Mach-O binary object file format parser and editor.

#include "core/io/file_access.h"
#include "core/object/ref_counted.h"

struct SegmentLayout;

class MachO : public RefCounted {
	ORBLIT_SOFTCLASS(MachO, RefCounted);

public:
	enum LoadCommandID {
		LC_SEGMENT = 0x00000001,
		LC_SYMTAB = 0x00000002,
		LC_SYMSEG = 0x00000003,
		LC_THREAD = 0x00000004,
		LC_UNIXTHREAD = 0x00000005,
		LC_LOADFVMLIB = 0x00000006,
		LC_IDFVMLIB = 0x00000007,
		LC_IDENT = 0x00000008,
		LC_FVMFILE = 0x00000009,
		LC_PREPAGE = 0x0000000a,
		LC_DYSYMTAB = 0x0000000b,
		LC_LOAD_DYLIB = 0x0000000c,
		LC_ID_DYLIB = 0x0000000d,
		LC_LOAD_DYLINKER = 0x0000000e,
		LC_ID_DYLINKER = 0x0000000f,
		LC_PREBOUND_DYLIB = 0x00000010,
		LC_ROUTINES = 0x00000011,
		LC_SUB_FRAMEWORK = 0x00000012,
		LC_SUB_UMBRELLA = 0x00000013,
		LC_SUB_CLIENT = 0x00000014,
		LC_SUB_LIBRARY = 0x00000015,
		LC_TWOLEVEL_HINTS = 0x00000016,
		LC_PREBIND_CKSUM = 0x00000017,
		LC_LOAD_WEAK_DYLIB = 0x80000018,
		LC_SEGMENT_64 = 0x00000019,
		LC_ROUTINES_64 = 0x0000001a,
		LC_UUID = 0x0000001b,
		LC_RPATH = 0x8000001c,
		LC_CODE_SIGNATURE = 0x0000001d,
		LC_SEGMENT_SPLIT_INFO = 0x0000001e,
		LC_REEXPORT_DYLIB = 0x8000001f,
		LC_LAZY_LOAD_DYLIB = 0x00000020,
		LC_ENCRYPTION_INFO = 0x00000021,
		LC_DYLD_INFO = 0x00000022,
		LC_DYLD_INFO_ONLY = 0x80000022,
		LC_LOAD_UPWARD_DYLIB = 0x80000023,
		LC_VERSION_MIN_MACOSX = 0x00000024,
		LC_VERSION_MIN_IPHONEOS = 0x00000025,
		LC_FUNCTION_STARTS = 0x00000026,
		LC_DYLD_ENVIRONMENT = 0x00000027,
		LC_MAIN = 0x80000028,
		LC_DATA_IN_CODE = 0x00000029,
		LC_SOURCE_VERSION = 0x0000002a,
		LC_DYLIB_CODE_SIGN_DRS = 0x0000002b,
		LC_ENCRYPTION_INFO_64 = 0x0000002c,
		LC_LINKER_OPTION = 0x0000002d,
		LC_LINKER_OPTIMIZATION_HINT = 0x0000002e,
		LC_VERSION_MIN_TVOS = 0x0000002f,
		LC_VERSION_MIN_WATCHOS = 0x00000030,
		LC_BUILD_VERSION = 0x00000032,
	};

	enum PlatformID {
		PLATFORM_UNKNOWN = 0,
		PLATFORM_MACOS = 1,
		PLATFORM_IOS = 2,
		PLATFORM_TVOS = 3,
		PLATFORM_WATCHOS = 4,
		PLATFORM_BRIDGEOS = 5,
		PLATFORM_MACCATALYST = 6,
		PLATFORM_IOSSIMULATOR = 7,
		PLATFORM_TVOSSIMULATOR = 8,
		PLATFORM_WATCHOSSIMULATOR = 9,
		PLATFORM_DRIVERKIT = 10,
		PLATFORM_VISIONOS = 11,
		PLATFORM_VISIONOSSIMULATOR = 12,
	};

	enum CPUType {
		CPU_TYPE_64BIT = 0x01000000,
		CPU_TYPE_X86 = 0x00000007,
		CPU_TYPE_ARM = 0x0000000C,
		CPU_TYPE_PPC = 0x00000012,
		CPU_TYPE_RISCV = 0x00000018,
	};

private:
	Ref<FileAccess> file;
	bool is_swapped = false; // The file is big endian.

	uint32_t cpu_type = 0;
	uint32_t cpu_subtype = 0;
	uint32_t align = 0; // As a power of two.
	uint64_t text_start = std::numeric_limits<uint64_t>::max(); // Of the first __text section.
	uint64_t text_size = 0; // Of the __TEXT segment.
	uint64_t commands_end = 0;
	uint64_t link_edit_command = 0; // Position of the __LINKEDIT segment command.
	uint64_t signature_command = 0; // Position of the code signature command.

	// Reads in the file's byte order.
	[[nodiscard]] uint32_t _word(uint64_t in_at) const;
	[[nodiscard]] uint64_t _address(uint64_t in_at, bool in_is_wide) const;
	void _store_word(uint64_t in_at, uint32_t in_value);
	void _store_address(uint64_t in_at, uint64_t in_value, bool in_is_wide);
	void _clear(uint64_t in_at, uint64_t in_length);

	void _read_commands(uint64_t in_at, uint32_t in_count);
	void _read_segment(uint64_t in_at, const SegmentLayout &in_layout);
	void _read_text_sections(uint64_t in_at, const SegmentLayout &in_layout);

	template <typename Matches>
	[[nodiscard]] uint64_t _find_blob(Matches in_matches) const;
	[[nodiscard]] PackedByteArray _blob(uint64_t in_at) const;
	[[nodiscard]] PackedByteArray _code_directory(uint8_t in_hash_size, uint8_t in_hash_type) const;

	[[nodiscard]] bool _add_signature_command();
	[[nodiscard]] bool _extend_link_edit(uint64_t in_end);

public:
	static bool is_macho(const String &in_path);
	static bool is_macho(const PackedByteArray &in_buffer);
	static bool is_macho(const Ref<FileAccess> &in_file);

	// These two read the field as stored, without swapping a big endian one.
	static uint32_t get_filetype(const String &in_path);
	static uint32_t get_filetype(const PackedByteArray &in_buffer);
	static uint32_t get_filetype(const Ref<FileAccess> &in_file);

	static uint32_t get_cputype(const String &in_path);
	static uint32_t get_cputype(const PackedByteArray &in_buffer);
	static uint32_t get_cputype(const Ref<FileAccess> &in_file);

	static String arch_name(uint32_t in_arch);

	bool open_file(const String &in_path);
	bool open_buffer(const PackedByteArray &in_buffer);
	bool open_file(const Ref<FileAccess> &in_file);

	uint64_t get_exe_base() const;
	uint64_t get_exe_limit() const;
	int32_t get_align() const;
	uint32_t get_cputype() const;
	uint32_t get_cpusubtype() const;
	uint64_t get_size() const;
	// How much of the file the signature covers.
	uint64_t get_code_limit() const;
	Ref<FileAccess> get_file() const;

	uint64_t get_signature_offset() const;
	uint64_t get_signature_size() const;
	bool is_signed() const;
	// Clears room for a signature of in_size bytes, adding the load command when needed.
	bool set_signature_size(uint64_t in_size);

	PackedByteArray get_cdhash_sha1() const;
	PackedByteArray get_cdhash_sha256() const;
	PackedByteArray get_requirements() const;
};

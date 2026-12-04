/**************************************************************************/
/*  test_macho.cpp                                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_macho)

#ifdef TOOLS_ENABLED

#include "core/io/file_access.h"
#include "core/io/marshalls.h"
#include "editor/export/lipo.h"
#include "editor/export/macho.h"
#include "tests/test_utils.h"

namespace TestMachO {

static constexpr uint32_t ARM64 = MachO::CPU_TYPE_64BIT | MachO::CPU_TYPE_ARM;
static constexpr uint32_t X86_64 = MachO::CPU_TYPE_64BIT | MachO::CPU_TYPE_X86;

static void append(PackedByteArray &r_bytes, const Vector<uint32_t> &in_words) {
	for (const uint32_t word : in_words) {
		for (int shift = 0; shift < 32; shift += 8) {
			r_bytes.push_back((word >> shift) & 0xFF);
		}
	}
}

// A 64 bit binary with a __TEXT segment, its __text section at 0x200, and __LINKEDIT.
static PackedByteArray thin_binary(uint32_t in_cpu) {
	PackedByteArray bytes;
	append(bytes, { 0xfeedfacf, in_cpu, 0, 2, 2, 224, 0, 0 });
	// __TEXT: 0x1000 bytes with one section.
	append(bytes, { MachO::LC_SEGMENT_64, 152, 0x45545f5f, 0x5458, 0, 0, 0x4000, 0, 0x1000, 0, 0, 0, 0, 0, 7, 5, 1, 0 });
	// __text in __TEXT, at 0x200, aligned to 4 bytes.
	append(bytes, { 0x65745f5f, 0x7478, 0, 0, 0x45545f5f, 0x5458, 0, 0, 0, 0, 16, 0, 0x200, 2, 0, 0, 0, 0, 0, 0 });
	// __LINKEDIT from 0x1000.
	append(bytes, { MachO::LC_SEGMENT_64, 72, 0x494c5f5f, 0x44454b4e, 0x5449, 0, 0x8000, 0, 0x1000, 0, 0x1000, 0, 0, 0, 7, 1, 0, 0 });
	bytes.resize_initialized(0x1000);
	return bytes;
}

static String write_temp(const String &in_name, const PackedByteArray &in_bytes) {
	const String path = TestUtils::get_temp_path(in_name);
	const Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE);
	REQUIRE(file.is_valid());
	file->store_buffer(in_bytes.ptr(), in_bytes.size());
	return path;
}

TEST_CASE("[Editor][MachO] An unsigned binary gains room for a signature") {
	const String path = write_temp("macho_unsigned", thin_binary(ARM64));
	{
		MachO macho;
		REQUIRE(macho.open_file(path));
		CHECK(macho.get_exe_base() == 0x200);
		CHECK(macho.get_exe_limit() == 0x1000);
		CHECK(macho.get_code_limit() == 0x1010);
		REQUIRE(macho.set_signature_size(100));
	}
	MachO macho;
	REQUIRE(macho.open_file(path));
	CHECK(macho.get_signature_offset() == 0x1010);
	CHECK(macho.get_signature_size() == 16384);
	CHECK(macho.get_size() == 0x1010 + 16384);
	CHECK_FALSE(macho.is_signed());
}

TEST_CASE("[Editor][MachO] A universal binary is joined and split again") {
	const Vector<String> thins = { write_temp("macho_arm", thin_binary(ARM64)), write_temp("macho_x86", thin_binary(X86_64)) };
	const String joined = TestUtils::get_temp_path("macho_universal");
	REQUIRE(LipO::create_file(joined, thins, { Vector2i(ARM64, 0), Vector2i(X86_64, 0) }));

	LipO universal;
	REQUIRE(universal.open_file(joined));
	REQUIRE(universal.get_arch_count() == 2);
	CHECK(universal.get_arch_cputype(1) == X86_64);
	const String extracted = TestUtils::get_temp_path("macho_extracted");
	REQUIRE(universal.extract_arch(1, extracted));
	CHECK(FileAccess::get_file_as_bytes(extracted) == thin_binary(X86_64));

	MUTE_ERROR_PRINTING
	CHECK_FALSE(LipO::create_file(joined, thins, { Vector2i(X86_64, 0), Vector2i(ARM64, 0) }));
	CHECK_FALSE(universal.open_file(thins[0]));
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[Editor][MachO] A load command that ends past the file is refused") {
	PackedByteArray bytes = thin_binary(ARM64);
	// The size of the first load command.
	encode_uint32(0x10000000, bytes.ptrw() + 36);
	const String path = write_temp("macho_long_command", bytes);
	MachO macho;
	MUTE_ERROR_PRINTING
	CHECK_FALSE(macho.open_file(path));
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[Editor][MachO] A damaged file is refused") {
	PackedByteArray endless;
	// It claims billions of commands and holds none.
	append(endless, { 0xfeedfacf, ARM64, 0, 2, 0xffffffff, 0, 0, 0 });

	MUTE_ERROR_PRINTING
	MachO macho;
	CHECK_FALSE(macho.open_file(write_temp("macho_endless", endless)));
	CHECK_FALSE(macho.open_buffer(endless));
	UNMUTE_ERROR_PRINTING
	CHECK_FALSE(MachO::is_macho(PackedByteArray()));
	CHECK_FALSE(LipO::is_lipo(PackedByteArray()));
}

} // namespace TestMachO

#endif // TOOLS_ENABLED

/**************************************************************************/
/*  lipo.cpp                                                              */

#include "lipo.h"

#include "core/io/file_access_packed_byte_array.h"
#include "editor/export/macho.h"

// The header is big endian. The wide form holds 64 bit offsets and sizes.
static constexpr uint32_t FAT_MAGIC = 0xcafebabe;
static constexpr uint32_t FAT_MAGIC_WIDE = 0xcafebabf;
static constexpr uint64_t FAT_HEADER_SIZE = 8;
static constexpr uint64_t ENTRY_SIZE = 20;
static constexpr uint64_t ENTRY_SIZE_WIDE = 32;

static Ref<FileAccess> _read_bytes(const PackedByteArray &in_buffer) {
	Ref<FileAccessPackedByteArray> file;
	file.instantiate();
	file->open_custom(in_buffer);
	return file;
}

// Reads in little endian order. Bytes past the end read as zero.
static uint32_t _word(const Ref<FileAccess> &in_file, uint64_t in_at) {
	uint8_t bytes[4] = {};
	if (in_at < in_file->get_length()) {
		in_file->seek(in_at);
		in_file->get_buffer(bytes, 4);
	}
	return uint32_t(bytes[0]) | (uint32_t(bytes[1]) << 8) | (uint32_t(bytes[2]) << 16) | (uint32_t(bytes[3]) << 24);
}

// A number as the header stores it.
static uint32_t _field(const Ref<FileAccess> &in_file, uint64_t in_at, bool in_is_swapped) {
	const uint32_t value = _word(in_file, in_at);
	return in_is_swapped ? BSWAP32(value) : value;
}

static uint64_t _long_field(const Ref<FileAccess> &in_file, uint64_t in_at, bool in_is_swapped) {
	const uint64_t first = _field(in_file, in_at, in_is_swapped);
	const uint64_t second = _field(in_file, in_at + 4, in_is_swapped);
	// A big endian number is stored high half first.
	return in_is_swapped ? (first << 32) | second : (second << 32) | first;
}

static bool _is_fat_magic(uint32_t in_magic) {
	return in_magic == FAT_MAGIC || in_magic == BSWAP32(FAT_MAGIC) || in_magic == FAT_MAGIC_WIDE || in_magic == BSWAP32(FAT_MAGIC_WIDE);
}

// Copies from the read position in blocks. A source that ends early gives a shorter copy.
static void _copy(const Ref<FileAccess> &in_from, const Ref<FileAccess> &in_to, uint64_t in_length) {
	uint8_t block[4096];
	uint64_t left = in_length;
	while (left > 0 && in_from->get_position() < in_from->get_length()) {
		const uint64_t wanted = MIN(left, uint64_t(sizeof(block)));
		const uint64_t count = in_from->get_buffer(block, wanted);
		if (count == 0) {
			return;
		}
		in_to->store_buffer(block, count);
		left -= wanted;
	}
}

bool LipO::is_lipo(const Ref<FileAccess> &in_file) {
	RETURN_VALUE_IF(in_file.is_null(), false);
	return _is_fat_magic(_word(in_file, in_file->get_position()));
}

bool LipO::is_lipo(const String &in_path) {
	const Ref<FileAccess> opened = FileAccess::open(in_path, FileAccess::READ);
	RETURN_VALUE_IF_MSG(opened.is_null(), false, vformat("LipO: Can't open file: \"%s\".", in_path));
	return is_lipo(opened);
}

bool LipO::is_lipo(const PackedByteArray &in_buffer) {
	return is_lipo(_read_bytes(in_buffer));
}

// What the header says about one input. An input that is not Mach-O needs in_type.
bool LipO::_describe(const Ref<FileAccess> &in_file, const Vector2i *in_type, FatArch &r_arch) {
	MachO macho;
	if (macho.open_file(in_file)) {
		r_arch = { macho.get_cputype(), macho.get_cpusubtype(), 0, macho.get_size(), uint32_t(macho.get_align()) };
		if (in_type) {
			const bool matches = r_arch.cputype == uint32_t(in_type->x) && r_arch.cpusubtype == uint32_t(in_type->y);
			RETURN_VALUE_IF_MSG(!matches, false, vformat("Mismatching MachO architecture: \"%s\".", in_file->get_path()));
		}
		return true;
	}
	if (!in_type) {
		RETURN_VALUE_AFTER_ERROR(false);
	}
	r_arch = { uint32_t(in_type->x), uint32_t(in_type->y), 0, in_file->get_length(), 3 };
	return true;
}

// Sets each slice's offset and writes the header that lists them.
void LipO::_write_header(const Ref<FileAccess> &in_file, Vector<FatArch> &io_archs, bool in_is_wide) {
	in_file->set_big_endian(true);
	in_file->store_32(in_is_wide ? FAT_MAGIC_WIDE : FAT_MAGIC);
	in_file->store_32(io_archs.size());
	uint64_t end = FAT_HEADER_SIZE + io_archs.size() * (in_is_wide ? ENTRY_SIZE_WIDE : ENTRY_SIZE);
	for (FatArch &arch : io_archs) {
		// The next boundary, which is always past the end of what came before.
		const uint64_t boundary = uint64_t(1) << arch.align;
		arch.offset = end + boundary - end % boundary;
		in_file->store_32(arch.cputype);
		in_file->store_32(arch.cpusubtype);
		if (in_is_wide) {
			in_file->store_64(arch.offset);
			in_file->store_64(arch.size);
			in_file->store_32(arch.align);
			in_file->store_32(0); // Reserved.
		} else {
			in_file->store_32(arch.offset);
			in_file->store_32(arch.size);
			in_file->store_32(arch.align);
		}
		end = arch.offset + arch.size;
	}
}

bool LipO::_create_file(const String &in_output_path, const Vector<Ref<FileAccess>> &in_files, const Vector<Vector2i> &in_cputypes) {
	const Ref<FileAccess> output = FileAccess::open(in_output_path, FileAccess::WRITE);
	RETURN_VALUE_IF_MSG(output.is_null(), false, vformat("LipO: Can't open file: \"%s\".", in_output_path));

	Vector<FatArch> slices;
	uint64_t total = 0;
	const bool is_typed = in_files.size() == in_cputypes.size();
	for (int i = 0; i < in_files.size(); i++) {
		FatArch arch;
		if (!_describe(in_files[i], is_typed ? &in_cputypes[i] : nullptr, arch)) {
			return false;
		}
		total += arch.size;
		slices.push_back(arch);
	}

	_write_header(output, slices, total >= std::numeric_limits<uint32_t>::max());
	for (int i = 0; i < slices.size(); i++) {
		while (output->get_position() < slices[i].offset) {
			output->store_8(0);
		}
		in_files[i]->seek(0);
		_copy(in_files[i], output, slices[i].size);
	}
	return true;
}

bool LipO::create_file(const String &in_output_path, const Vector<String> &in_paths, const Vector<Vector2i> &in_cputypes) {
	Vector<Ref<FileAccess>> files;
	for (const String &path : in_paths) {
		const Ref<FileAccess> input = FileAccess::open(path, FileAccess::READ);
		RETURN_VALUE_IF_MSG(input.is_null(), false, vformat("LipO: Can't open file: \"%s\".", path));
		files.push_back(input);
	}
	return _create_file(in_output_path, files, in_cputypes);
}

bool LipO::create_file(const String &in_output_path, const Vector<PackedByteArray> &in_buffers, const Vector<Vector2i> &in_cputypes) {
	Vector<Ref<FileAccess>> files;
	for (const PackedByteArray &buffer : in_buffers) {
		files.push_back(_read_bytes(buffer));
	}
	return _create_file(in_output_path, files, in_cputypes);
}

bool LipO::open_file(const Ref<FileAccess> &in_file) {
	close();
	RETURN_VALUE_IF(in_file.is_null(), false);

	const uint64_t start = in_file->get_position();
	const uint32_t magic = _word(in_file, start);
	RETURN_VALUE_IF_MSG(!_is_fat_magic(magic), false, vformat("LipO: Invalid fat binary: \"%s\".", in_file->get_path()));
	file = in_file;

	const bool is_swapped = magic == BSWAP32(FAT_MAGIC) || magic == BSWAP32(FAT_MAGIC_WIDE);
	const bool is_wide = magic == FAT_MAGIC_WIDE || magic == BSWAP32(FAT_MAGIC_WIDE);
	const uint32_t count = _field(in_file, start + 4, is_swapped);
	uint64_t at = start + FAT_HEADER_SIZE;
	// Entries past the end are dropped, so a damaged count cannot exhaust memory.
	for (uint32_t i = 0; i < count && at < in_file->get_length(); i++, at += is_wide ? ENTRY_SIZE_WIDE : ENTRY_SIZE) {
		archs.push_back(_read_entry(in_file, at, is_wide, is_swapped));
	}
	return true;
}

LipO::FatArch LipO::_read_entry(const Ref<FileAccess> &in_file, uint64_t in_at, bool in_is_wide, bool in_is_swapped) {
	FatArch arch;
	arch.cputype = _field(in_file, in_at, in_is_swapped);
	arch.cpusubtype = _field(in_file, in_at + 4, in_is_swapped);
	if (in_is_wide) {
		arch.offset = _long_field(in_file, in_at + 8, in_is_swapped);
		arch.size = _long_field(in_file, in_at + 16, in_is_swapped);
		arch.align = _field(in_file, in_at + 24, in_is_swapped);
	} else {
		arch.offset = _field(in_file, in_at + 8, in_is_swapped);
		arch.size = _field(in_file, in_at + 12, in_is_swapped);
		arch.align = _field(in_file, in_at + 16, in_is_swapped);
	}
	return arch;
}

bool LipO::open_file(const String &in_path) {
	const Ref<FileAccess> opened = FileAccess::open(in_path, FileAccess::READ);
	RETURN_VALUE_IF_MSG(opened.is_null(), false, vformat("LipO: Can't open file: \"%s\".", in_path));
	return open_file(opened);
}

bool LipO::open_buffer(const PackedByteArray &in_buffer) {
	return open_file(_read_bytes(in_buffer));
}

int LipO::get_arch_count() const {
	RETURN_VALUE_IF_MSG(file.is_null(), 0, "LipO: File not opened.");
	return archs.size();
}

uint32_t LipO::get_arch_cputype(int in_index) const {
	RETURN_VALUE_IF_MSG(file.is_null(), 0, "LipO: File not opened.");
	RETURN_VALUE_IF_BAD_INDEX(in_index, archs.size(), 0);
	return archs[in_index].cputype;
}

uint32_t LipO::get_arch_cpusubtype(int in_index) const {
	RETURN_VALUE_IF_MSG(file.is_null(), 0, "LipO: File not opened.");
	RETURN_VALUE_IF_BAD_INDEX(in_index, archs.size(), 0);
	return archs[in_index].cpusubtype;
}

bool LipO::extract_arch(int in_index, const String &in_path) {
	RETURN_VALUE_IF_MSG(file.is_null(), false, "LipO: File not opened.");
	RETURN_VALUE_IF_BAD_INDEX(in_index, archs.size(), false);

	const Ref<FileAccess> output = FileAccess::open(in_path, FileAccess::WRITE);
	RETURN_VALUE_IF_MSG(output.is_null(), false, vformat("LipO: Can't open file: \"%s\".", in_path));

	file->seek(archs[in_index].offset);
	_copy(file, output, archs[in_index].size);
	return true;
}

void LipO::close() {
	archs.clear();
	file = Ref<FileAccess>();
}

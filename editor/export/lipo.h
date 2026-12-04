/**************************************************************************/
/*  lipo.h                                                                */

#pragma once

// Universal / Universal 2 fat binary file creator and extractor.

#include "core/io/file_access.h"
#include "core/object/ref_counted.h"

class LipO : public RefCounted {
	ORBLIT_SOFTCLASS(LipO, RefCounted);

	struct FatArch {
		uint32_t cputype;
		uint32_t cpusubtype;
		uint64_t offset;
		uint64_t size;
		uint32_t align;
	};

	Ref<FileAccess> file;
	Vector<FatArch> archs;

	[[nodiscard]] static FatArch _read_entry(const Ref<FileAccess> &in_file, uint64_t in_at, bool in_is_wide, bool in_is_swapped);
	[[nodiscard]] static bool _describe(const Ref<FileAccess> &in_file, const Vector2i *in_type, FatArch &r_arch);
	static void _write_header(const Ref<FileAccess> &in_file, Vector<FatArch> &io_archs, bool in_is_wide);
	static bool _create_file(const String &in_output_path, const Vector<Ref<FileAccess>> &in_files, const Vector<Vector2i> &in_cputypes);

public:
	static bool is_lipo(const String &in_path);
	static bool is_lipo(const PackedByteArray &in_buffer);
	static bool is_lipo(const Ref<FileAccess> &in_file);

	// Joins thin binaries. in_cputypes, one type and subtype for each input, is checked
	// against Mach-O inputs and names the others.
	static bool create_file(const String &in_output_path, const Vector<String> &in_paths, const Vector<Vector2i> &in_cputypes = Vector<Vector2i>());
	static bool create_file(const String &in_output_path, const Vector<PackedByteArray> &in_buffers, const Vector<Vector2i> &in_cputypes = Vector<Vector2i>());

	bool open_file(const String &in_path);
	bool open_buffer(const PackedByteArray &in_buffer);
	bool open_file(const Ref<FileAccess> &in_file);

	int get_arch_count() const;
	uint32_t get_arch_cputype(int in_index) const;
	uint32_t get_arch_cpusubtype(int in_index) const;
	bool extract_arch(int in_index, const String &in_path);

	void close();
};

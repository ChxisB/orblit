/**************************************************************************/
/*  file_access_pack.h                                                    */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/list.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_uid.h"
#include "core/string/print_string.h"

// Orblit's packed file magic header ("OPCK" in ASCII).
#define PACK_HEADER_MAGIC 0x4B43504F

#define PACK_FORMAT_VERSION_V2 2
#define PACK_FORMAT_VERSION_V3 3
#define PACK_FORMAT_VERSION_V4 4

// The current packed file format version number.
#define PACK_FORMAT_VERSION PACK_FORMAT_VERSION_V4

enum PackFlags {
	PACK_DIR_ENCRYPTED = 1 << 0,
	PACK_REL_FILEBASE = 1 << 1,
	PACK_SPARSE_BUNDLE = 1 << 2,
};

enum PackFileFlags {
	PACK_FILE_ENCRYPTED = 1 << 0,
	PACK_FILE_REMOVAL = 1 << 1,
	PACK_FILE_DELTA = 1 << 2,
};

class PackSource;

class PackedData {
	friend class FileAccessPack;
	friend class DirAccessPack;
	friend class PackSource;

public:
	struct PackedFile {
		String pack;
		uint64_t offset; //if offset is ZERO, the file was ERASED
		uint64_t size;
		uint8_t md5[16];
		PackSource *src = nullptr;
		bool encrypted;
		bool bundle;
		bool delta;
		String salt;
	};

private:
	struct PackedDir {
		PackedDir *parent = nullptr;
		String name;
		HashMap<String, PackedDir *> subdirs;
		HashSet<String> files;
	};

	struct PathMD5 {
		uint64_t a = 0;
		uint64_t b = 0;

		bool operator==(const PathMD5 &in_val) const {
			return (a == in_val.a) && (b == in_val.b);
		}
		static uint32_t hash(const PathMD5 &in_val) {
			uint32_t h = hash_murmur3_one_32(in_val.a);
			return hash_fmix32(hash_murmur3_one_32(in_val.b, h));
		}

		PathMD5() {}

		explicit PathMD5(const Vector<uint8_t> &in_buf_arg) {
			a = *((uint64_t *)&in_buf_arg[0]);
			b = *((uint64_t *)&in_buf_arg[8]);
		}
	};

	HashMap<PathMD5, PackedFile, PathMD5> files;
	HashMap<PathMD5, Vector<PackedFile>, PathMD5> delta_patches;

	Vector<PackSource *> sources;

	PackedDir *root = nullptr;

	static inline PackedData *singleton = nullptr;
	bool disabled = false;

	void _free_packed_dirs(PackedDir *in_dir_arg);
	void _get_file_paths(PackedDir *in_dir_arg, const String &in_parent_dir, HashSet<String> &out_paths) const;

	_FORCE_INLINE_ PathMD5 _get_simplified_path(const String &in_path) {
		String simplified_path = in_path;
		if (simplified_path.begins_with("uid://")) {
			simplified_path = ResourceUID::uid_to_path(simplified_path);
		}
		simplified_path = simplified_path.simplify_path().trim_prefix("res://");
		return PathMD5(simplified_path.md5_buffer());
	}

public:
	void add_pack_source(PackSource *in_source);
	void add_path(const String &in_pkg_path, const String &in_path, uint64_t in_ofs, uint64_t in_size_arg, const uint8_t *in_md5, PackSource *in_src, bool in_replace_files, bool in_encrypted = false, bool in_bundle = false, bool in_delta_arg = false, const String &in_salt = String()); // for PackSource
	void remove_path(const String &in_path);
	uint8_t *get_file_hash(const String &in_path);
	Vector<PackedFile> get_delta_patches(const String &in_path) const;
	bool has_delta_patches(const String &in_path) const;
	HashSet<String> get_file_paths() const;

	void set_disabled(bool in_disabled) { disabled = in_disabled; }
	_FORCE_INLINE_ bool is_disabled() const { return disabled; }

	static PackedData *get_singleton() { return singleton; }
	Error add_pack(const String &in_path, bool in_replace_files, uint64_t in_offset_arg, const Vector<uint8_t> &in_decryption_key = Vector<uint8_t>());

	void clear();

	_FORCE_INLINE_ Ref<FileAccess> try_open_path(const String &in_path, const Vector<uint8_t> &in_decryption_key = Vector<uint8_t>());
	_FORCE_INLINE_ bool has_path(const String &in_path);

	_FORCE_INLINE_ int64_t get_size(const String &in_path);

	_FORCE_INLINE_ Ref<DirAccess> try_open_directory(const String &in_path);
	_FORCE_INLINE_ bool has_directory(const String &in_path);

	PackedData();
	~PackedData();
};

class PackSource {
public:
	virtual bool try_open_pack(const String &in_path, bool in_replace_files, uint64_t in_offset_arg, const Vector<uint8_t> &in_decryption_key = Vector<uint8_t>()) = 0;
	virtual Ref<FileAccess> get_file(const String &in_path, PackedData::PackedFile *in_file, const Vector<uint8_t> &in_decryption_key = Vector<uint8_t>()) = 0;
	virtual ~PackSource() {}
};

class PackedSourcePCK : public PackSource {
public:
	virtual bool try_open_pack(const String &in_path, bool in_replace_files, uint64_t in_offset_arg, const Vector<uint8_t> &in_decryption_key = Vector<uint8_t>()) override;
	virtual Ref<FileAccess> get_file(const String &in_path, PackedData::PackedFile *in_file, const Vector<uint8_t> &in_decryption_key = Vector<uint8_t>()) override;
};

class PackedSourceDirectory : public PackSource {
	void add_directory(const String &in_path, bool in_replace_files);

public:
	virtual bool try_open_pack(const String &in_path, bool in_replace_files, uint64_t in_offset_arg, const Vector<uint8_t> &in_decryption_key = Vector<uint8_t>()) override;
	virtual Ref<FileAccess> get_file(const String &in_path, PackedData::PackedFile *in_file, const Vector<uint8_t> &in_decryption_key = Vector<uint8_t>()) override;
};

class FileAccessPack : public FileAccess {
	ORBLIT_SOFTCLASS(FileAccessPack, FileAccess);
	PackedData::PackedFile pf;

	String path;
	mutable uint64_t pos;
	mutable bool eof;
	uint64_t off;

	Ref<FileAccess> f;
	virtual Error open_internal(const String &in_path, int in_mode_flags) override;
	virtual uint64_t _get_modified_time(const String &in_file) override { return 0; }
	virtual uint64_t _get_access_time(const String &in_file) override { return 0; }
	virtual int64_t _get_size(const String &in_file) override { return -1; }
	virtual BitField<FileAccess::UnixPermissionFlags> _get_unix_permissions(const String &in_file) override { return 0; }
	virtual Error _set_unix_permissions(const String &in_file, BitField<FileAccess::UnixPermissionFlags> in_permissions) override { return FAILED; }

	virtual bool _get_hidden_attribute(const String &in_file) override { return false; }
	virtual Error _set_hidden_attribute(const String &in_file, bool in_hidden) override { return ERR_UNAVAILABLE; }
	virtual bool _get_read_only_attribute(const String &in_file) override { return false; }
	virtual Error _set_read_only_attribute(const String &in_file, bool in_ro) override { return ERR_UNAVAILABLE; }

public:
	virtual bool is_open() const override;

	virtual String get_path() const override { return path; }
	virtual String get_path_absolute() const override { return path; }

	virtual void seek(uint64_t in_position) override;
	virtual void seek_end(int64_t in_position = 0) override;
	virtual uint64_t get_position() const override;
	virtual uint64_t get_length() const override;

	virtual bool eof_reached() const override;

	virtual uint64_t get_buffer(uint8_t *in_dst, uint64_t in_length_arg) const override;

	virtual void set_big_endian(bool in_big_endian) override;

	virtual Error get_error() const override;

	virtual Error resize(int64_t in_length_arg) override { return ERR_UNAVAILABLE; }
	virtual void flush() override;
	virtual bool store_buffer(const uint8_t *in_src, uint64_t in_length_arg) override;

	virtual bool file_exists(const String &in_name_arg) override;

	virtual void close() override;

	FileAccessPack(const String &in_path, const PackedData::PackedFile &in_file, const Vector<uint8_t> &in_decryption_key = Vector<uint8_t>());
};

int64_t PackedData::get_size(const String &in_path) {
	HashMap<PathMD5, PackedFile, PathMD5>::Iterator E = files.find(_get_simplified_path(in_path));
	if (!E) {
		return -1; // File not found.
	}
	if (E->value.offset == 0) {
		return -1; // File was erased.
	}
	return E->value.size;
}

Ref<FileAccess> PackedData::try_open_path(const String &in_path, const Vector<uint8_t> &in_decryption_key) {
	HashMap<PathMD5, PackedFile, PathMD5>::Iterator E = files.find(_get_simplified_path(in_path));
	if (!E) {
		return nullptr; // Not found.
	}

	return E->value.src->get_file(in_path, &E->value, in_decryption_key);
}

bool PackedData::has_path(const String &in_path) {
	return files.has(_get_simplified_path(in_path));
}

bool PackedData::has_directory(const String &in_path) {
	Ref<DirAccess> da = try_open_directory(in_path);
	if (da.is_valid()) {
		return true;
	} else {
		return false;
	}
}

class DirAccessPack : public DirAccess {
	ORBLIT_SOFTCLASS(DirAccessPack, DirAccess);
	PackedData::PackedDir *current;

	List<String> list_dirs;
	List<String> list_files;
	bool cdir = false;

	PackedData::PackedDir *_find_dir(const String &in_dir_arg);

public:
	virtual Error list_dir_begin() override;
	virtual String get_next() override;
	virtual bool current_is_dir() const override;
	virtual bool current_is_hidden() const override;
	virtual void list_dir_end() override;

	virtual int get_drive_count() override;
	virtual String get_drive(int in_drive) override;

	virtual Error change_dir(String in_dir_arg) override;
	virtual String get_current_dir(bool in_include_drive = true) const override;

	virtual bool file_exists(String in_file) override;
	virtual bool dir_exists(String in_dir_arg) override;

	virtual Error make_dir(String in_dir_arg) override;

	virtual Error rename(String in_from, String in_to) override;
	virtual Error remove(String in_name_arg) override;

	uint64_t get_space_left() override;

	virtual bool is_link(String in_file) override { return false; }
	virtual String read_link(String in_file) override { return in_file; }
	virtual Error create_link(String in_source, String in_target) override { return FAILED; }

	virtual String get_filesystem_type() const override;

	DirAccessPack();
};

Ref<DirAccess> PackedData::try_open_directory(const String &in_path) {
	Ref<DirAccess> da = heap_new(DirAccessPack());
	if (da->change_dir(in_path) != OK) {
		da = Ref<DirAccess>();
	}
	return da;
}

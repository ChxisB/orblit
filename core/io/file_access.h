/**************************************************************************/
/*  file_access.h                                                         */

#pragma once

#include "core/io/compression.h"
#include "core/math/math_defs.h"
#include "core/object/ref_counted.h"
#include "core/os/memory.h"
#include "core/string/ustring.h"
#include "core/typedefs.h"
#include "core/variant/type_info.h"

/**
 * Multi-Platform abstraction for accessing to files.
 */

class FileAccess : public RefCounted {
	ORBLIT_CLASS(FileAccess, RefCounted);

public:
	enum AccessType : int32_t {
		ACCESS_RESOURCES,
		ACCESS_USERDATA,
		ACCESS_FILESYSTEM,
		ACCESS_PIPE,
		ACCESS_MAX
	};

	enum ModeFlags : int32_t {
		READ = 1,
		WRITE = 2,
		READ_WRITE = 3,
		WRITE_READ = 7,
		SKIP_PACK = 16,
	};

	enum UnixPermissionFlags : int32_t {
		UNIX_EXECUTE_OTHER = 0x001,
		UNIX_WRITE_OTHER = 0x002,
		UNIX_READ_OTHER = 0x004,
		UNIX_EXECUTE_GROUP = 0x008,
		UNIX_WRITE_GROUP = 0x010,
		UNIX_READ_GROUP = 0x020,
		UNIX_EXECUTE_OWNER = 0x040,
		UNIX_WRITE_OWNER = 0x080,
		UNIX_READ_OWNER = 0x100,
		UNIX_RESTRICTED_DELETE = 0x200,
		UNIX_SET_GROUP_ID = 0x400,
		UNIX_SET_USER_ID = 0x800,
	};

	enum CompressionMode : int32_t {
		COMPRESSION_FASTLZ = Compression::MODE_FASTLZ,
		COMPRESSION_DEFLATE = Compression::MODE_DEFLATE,
		COMPRESSION_ZSTD = Compression::MODE_ZSTD,
		COMPRESSION_GZIP = Compression::MODE_GZIP,
		COMPRESSION_BROTLI = Compression::MODE_BROTLI,
	};

	typedef void (*FileCloseFailNotify)(const String &);

	typedef Ref<FileAccess> (*CreateFunc)();
	bool big_endian = false;
	bool real_is_double = false;

	virtual BitField<UnixPermissionFlags> _get_unix_permissions(const String &in_file) = 0;
	virtual Error _set_unix_permissions(const String &in_file, BitField<UnixPermissionFlags> in_permissions) = 0;

	virtual bool _get_hidden_attribute(const String &in_file) = 0;
	virtual Error _set_hidden_attribute(const String &in_file, bool in_hidden) = 0;
	virtual bool _get_read_only_attribute(const String &in_file) = 0;
	virtual Error _set_read_only_attribute(const String &in_file, bool in_ro) = 0;

	virtual PackedByteArray _get_extended_attribute(const String &in_file, const String &in_attribute_name) { return PackedByteArray(); }
	virtual Error _set_extended_attribute(const String &in_file, const String &in_attribute_name, const PackedByteArray &in_data_arg) { return ERR_UNAVAILABLE; }
	virtual Error _remove_extended_attribute(const String &in_file, const String &in_attribute_name) { return ERR_UNAVAILABLE; }
	virtual PackedStringArray _get_extended_attributes_list(const String &in_file) { return PackedStringArray(); }

protected:
	static void register_members();

	friend class Main;
	AccessType get_access_type() const;
	virtual String fix_path(const String &in_path) const;
	virtual Error open_internal(const String &in_path, int in_mode_flags) = 0; ///< open a file
	virtual uint64_t _get_modified_time(const String &in_file) = 0;
	virtual uint64_t _get_access_time(const String &in_file) = 0;
	virtual int64_t _get_size(const String &in_file) = 0;
	virtual void _set_access_type(AccessType in_access);

	static inline FileCloseFailNotify close_fail_notify = nullptr;

private:
	static inline bool backup_save = false;
	static inline thread_local Error last_file_open_error = OK;

	AccessType _access_type = ACCESS_FILESYSTEM;
	static inline CreateFunc create_func[ACCESS_MAX]; /** default file access creation function for a platform */
	template <typename T>
	static Ref<FileAccess> _create_builtin() {
		return heap_new(T);
	}

	static Ref<FileAccess> _open(const String &in_path, ModeFlags in_mode_flags);

	bool _is_temp_file = false;
	bool _temp_keep_after_use = false;
	String _temp_path;
	void _delete_temp();

	static Ref<FileAccess> _create_temp(ModeFlags in_mode_flags, const String &in_prefix = "", const String &in_extension = "", bool in_keep = false);

public:
	static void set_file_close_fail_notify_callback(FileCloseFailNotify in_cbk) { close_fail_notify = in_cbk; }

	virtual bool is_open() const = 0; ///< true when file is open

	virtual String get_path() const { return ""; } /// returns the path for the current open file
	virtual String get_path_absolute() const { return ""; } /// returns the absolute path for the current open file

	virtual void seek(uint64_t in_position) = 0; ///< seek to a given position
	virtual void seek_end(int64_t in_position = 0) = 0; ///< seek from the end of file with negative offset
	virtual uint64_t get_position() const = 0; ///< get position in the file
	virtual uint64_t get_length() const = 0; ///< get size of the file

	virtual bool eof_reached() const = 0; ///< reading passed EOF

	virtual uint8_t get_8() const; ///< get a byte
	virtual uint16_t get_16() const; ///< get 16 bits uint
	virtual uint32_t get_32() const; ///< get 32 bits uint
	virtual uint64_t get_64() const; ///< get 64 bits uint

	virtual float get_half() const;
	virtual float get_float() const;
	virtual double get_double() const;
	virtual real_t get_real() const;

	Variant get_var(bool in_allow_objects = false) const;

	virtual uint64_t get_buffer(uint8_t *in_dst, uint64_t in_length_arg) const = 0; ///< get an array of bytes, needs to be overwritten by children.
	Vector<uint8_t> get_buffer(int64_t in_length_arg) const;
	virtual String get_line() const;
	virtual String get_token() const;
	virtual Vector<String> get_csv_line(const String &in_delim = ",") const;
	String get_as_text() const;
	virtual String get_as_utf8_string() const;

	/**

	 * Use this for files WRITTEN in _big_ endian machines (ie, amiga/mac)
	 * It's not about the current CPU type but file formats.
	 * This flag gets reset to `false` (little endian) on each open.
	 */
	virtual void set_big_endian(bool in_big_endian) { big_endian = in_big_endian; }
	inline bool is_big_endian() const { return big_endian; }

	virtual Error get_error() const = 0; ///< get last error

	virtual Error resize(int64_t in_length_arg) = 0;
	virtual void flush() = 0;
	virtual bool store_8(uint8_t in_dest); ///< store a byte
	virtual bool store_16(uint16_t in_dest); ///< store 16 bits uint
	virtual bool store_32(uint32_t in_dest); ///< store 32 bits uint
	virtual bool store_64(uint64_t in_dest); ///< store 64 bits uint

	virtual bool store_half(float in_dest);
	virtual bool store_float(float in_dest);
	virtual bool store_double(double in_dest);
	virtual bool store_real(real_t in_real);

	virtual bool store_string(const String &in_string_arg);
	virtual bool store_line(const String &in_line);
	virtual bool store_csv_line(const Vector<String> &in_values_arg, const String &in_delim = ",");

	virtual bool store_pascal_string(const String &in_string_arg);
	virtual String get_pascal_string();

	virtual bool store_buffer(const uint8_t *in_src, uint64_t in_length_arg) = 0; ///< store an array of bytes, needs to be overwritten by children.
	bool store_buffer(const Vector<uint8_t> &in_buffer_arg);

	bool store_var(const Variant &in_var_arg, bool in_full_objects = false);

	virtual void close() = 0;

	virtual bool file_exists(const String &in_name_arg) = 0; ///< return true if a file exists

	virtual Error reopen(const String &in_path, int in_mode_flags); ///< does not change the AccessType

	static Ref<FileAccess> create(AccessType in_access); /// Create a file access (for the current platform) this is the only portable way of accessing files.
	static Ref<FileAccess> create_for_path(const String &in_path);
	static Ref<FileAccess> open(const String &in_path, int in_mode_flags, Error *out_error_arg = nullptr); /// Create a file access (for the current platform) this is the only portable way of accessing files.
	static Ref<FileAccess> create_temp(ModeFlags in_mode_flags, const String &in_prefix = "", const String &in_extension = "", bool in_keep = false, Error *out_error_arg = nullptr);

	static Ref<FileAccess> open_encrypted(const String &in_path, ModeFlags in_mode_flags, const Vector<uint8_t> &in_key, const Vector<uint8_t> &in_iv_arg = Vector<uint8_t>());
	static Ref<FileAccess> open_encrypted_pass(const String &in_path, ModeFlags in_mode_flags, const String &in_pass);
	static Ref<FileAccess> open_compressed(const String &in_path, ModeFlags in_mode_flags, CompressionMode in_compress_mode = COMPRESSION_FASTLZ);
	static Error get_open_error();

	static CreateFunc get_create_func(AccessType in_access);
	static bool exists(const String &in_name_arg); ///< return true if a file exists
	static uint64_t get_modified_time(const String &in_file);
	static uint64_t get_access_time(const String &in_file);
	static int64_t get_size(const String &in_file);
	static BitField<FileAccess::UnixPermissionFlags> get_unix_permissions(const String &in_file);
	static Error set_unix_permissions(const String &in_file, BitField<FileAccess::UnixPermissionFlags> in_permissions);

	static bool get_hidden_attribute(const String &in_file);
	static Error set_hidden_attribute(const String &in_file, bool in_hidden);
	static bool get_read_only_attribute(const String &in_file);
	static Error set_read_only_attribute(const String &in_file, bool in_ro);

	static PackedByteArray get_extended_attribute(const String &in_file, const String &in_attribute_name);
	static String get_extended_attribute_string(const String &in_file, const String &in_attribute_name);
	static Error set_extended_attribute(const String &in_file, const String &in_attribute_name, const PackedByteArray &in_data_arg);
	static Error set_extended_attribute_string(const String &in_file, const String &in_attribute_name, const String &in_data_arg);
	static Error remove_extended_attribute(const String &in_file, const String &in_attribute_name);
	static PackedStringArray get_extended_attributes_list(const String &in_file);

	static void set_backup_save(bool in_enable) { backup_save = in_enable; }
	static bool is_backup_save_enabled() { return backup_save; }

	static String get_md5(const String &in_file);
	static String get_sha256(const String &in_file);
	static String get_multiple_md5(const Vector<String> &in_file);

	static Vector<uint8_t> get_file_as_bytes(const String &in_path, Error *out_error_arg = nullptr);
	static String get_file_as_string(const String &in_path, Error *out_error_arg = nullptr);

	static PackedByteArray _get_file_as_bytes(const String &in_path) { return get_file_as_bytes(in_path, &last_file_open_error); }
	static String _get_file_as_string(const String &in_path) { return get_file_as_string(in_path, &last_file_open_error); }

	template <typename T>
	static void make_default(AccessType in_access) {
		create_func[in_access] = _create_builtin<T>;
	}

public:
	virtual ~FileAccess();
};

DECLARE_VARIANT_ENUM(FileAccess::CompressionMode);
DECLARE_VARIANT_ENUM(FileAccess::ModeFlags);
DECLARE_VARIANT_BITFIELD(FileAccess::UnixPermissionFlags);

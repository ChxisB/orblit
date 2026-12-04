/**************************************************************************/
/*  dir_access.h                                                          */

#pragma once

#include "core/object/ref_counted.h"
#include "core/string/ustring.h"
#include "core/typedefs.h"

//@ TODO, excellent candidate for THREAD_SAFE MACRO, should go through all these and add THREAD_SAFE where it applies
class DirAccess : public RefCounted {
	ORBLIT_CLASS(DirAccess, RefCounted);

public:
	enum AccessType : int32_t {
		ACCESS_RESOURCES,
		ACCESS_USERDATA,
		ACCESS_FILESYSTEM,
		ACCESS_MAX
	};

	typedef Ref<DirAccess> (*CreateFunc)();

private:
	AccessType _access_type = ACCESS_FILESYSTEM;
	static CreateFunc create_func[ACCESS_MAX]; ///< set this to instance a filesystem object
	static Ref<DirAccess> _open(const String &in_path);

	Error _copy_dir(Ref<DirAccess> &in_target_da, const String &in_to, int in_chmod_flags, bool in_copy_links);
	PackedStringArray _get_contents(bool in_directories);

	static inline thread_local Error last_dir_open_error = OK;
	bool include_navigational = false;
	bool include_hidden = false;

	bool _is_temp = false;
	bool _temp_keep_after_free = false;
	String _temp_path;
	void _delete_temp();

	static Ref<DirAccess> _create_temp(const String &in_prefix = "", bool in_keep = false);

protected:
	static void register_members();

	String _get_root_path() const;
	virtual String _get_root_string() const;

	AccessType get_access_type() const;
	virtual String fix_path(const String &in_path) const;

	template <typename T>
	static Ref<DirAccess> _create_builtin() {
		return heap_new(T);
	}

public:
	virtual Error list_dir_begin() = 0; ///< This starts dir listing
	virtual String get_next() = 0;
	virtual bool current_is_dir() const = 0;
	virtual bool current_is_hidden() const = 0;

	virtual void list_dir_end() = 0; ///<

	virtual int get_drive_count() = 0;
	virtual String get_drive(int in_drive) = 0;
	virtual String get_drive_label(int in_drive) { return String(); }
	virtual int get_current_drive();
	virtual bool drives_are_shortcuts();

	virtual Error change_dir(String in_dir_arg) = 0; ///< can be relative or absolute, return false on success
	virtual String get_current_dir(bool in_include_drive = true) const = 0; ///< return current dir location
	virtual Error make_dir(String in_dir_arg) = 0;
	virtual Error make_dir_recursive(const String &in_dir_arg);
	virtual Error erase_contents_recursive(); //super dangerous, use with care!

	virtual bool file_exists(String in_file) = 0;
	virtual bool dir_exists(String in_dir_arg) = 0;
	virtual bool is_readable(String in_dir_arg) { return true; }
	virtual bool is_writable(String in_dir_arg) { return true; }
	static bool exists(const String &in_dir_arg);
	virtual uint64_t get_space_left() = 0;

	Error copy_dir(const String &in_from, String in_to, int in_chmod_flags = -1, bool in_copy_links = false);
	virtual Error copy(const String &in_from, const String &in_to, int in_chmod_flags = -1);
	virtual Error rename(String in_from, String in_to) = 0;
	virtual Error remove(String in_name_arg) = 0;

	virtual bool is_link(String in_file) = 0;
	virtual String read_link(String in_file) = 0;
	virtual Error create_link(String in_source, String in_target) = 0;

	// Meant for editor code when we want to quickly remove a file without custom
	// handling (e.g. removing a cache file).
	static void remove_file_or_error(const String &in_path) {
		Ref<DirAccess> da = create(ACCESS_FILESYSTEM);
		if (da->file_exists(in_path)) {
			if (da->remove(in_path) != OK) {
				RETURN_AFTER_ERROR_MSG(vformat("Cannot remove file or directory: '%s'.", in_path));
			}
		} else {
			RETURN_AFTER_ERROR_MSG(vformat("Cannot remove non-existent file or directory: '%s'.", in_path));
		}
	}

	virtual String get_filesystem_type() const = 0;
	static String get_full_path(const String &in_path, AccessType in_access);
	static Ref<DirAccess> create_for_path(const String &in_path);

	static Ref<DirAccess> create(AccessType in_access);
	static Error get_open_error();

	template <typename T>
	static void make_default(AccessType in_access) {
		create_func[in_access] = _create_builtin<T>;
	}

	static Ref<DirAccess> open(const String &in_path, Error *out_error_arg = nullptr);
	static Ref<DirAccess> create_temp(const String &in_prefix = "", bool in_keep = false, Error *out_error_arg = nullptr);

	static int _get_drive_count();
	static String _get_drive_name(int in_idx_arg);
	static String _get_drive_label(int in_idx_arg);

	static Error make_dir_absolute(const String &in_dir_arg);
	static Error make_dir_recursive_absolute(const String &in_dir_arg);
	static bool dir_exists_absolute(const String &in_dir_arg);

	static Error copy_absolute(const String &in_from, const String &in_to, int in_chmod_flags = -1);
	static Error rename_absolute(const String &in_from, const String &in_to);
	static Error remove_absolute(const String &in_path);

	PackedStringArray get_files();
	static PackedStringArray get_files_at(const String &in_path);
	PackedStringArray get_directories();
	static PackedStringArray get_directories_at(const String &in_path);
	String _get_next();

	void set_include_navigational(bool in_enable);
	bool get_include_navigational() const;
	void set_include_hidden(bool in_enable);
	bool get_include_hidden() const;

	virtual bool is_case_sensitive(const String &in_path) const;
	virtual bool is_bundle(const String &in_file) const { return false; }
	virtual bool is_equivalent(const String &in_path_a, const String &in_path_b) const;

public:
	virtual ~DirAccess();
};

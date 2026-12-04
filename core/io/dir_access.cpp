/**************************************************************************/
/*  dir_access.cpp                                                        */

#include "dir_access.h"

#include "core/config/project_settings.h"
#include "core/containers/local_vector.h"
#include "core/io/file_access.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "core/os/time.h"

String DirAccess::_get_root_path() const {
	switch (_access_type) {
		case ACCESS_RESOURCES:
			return ProjectSettings::get_singleton()->get_resource_path();
		case ACCESS_USERDATA:
			return OS::get_singleton()->get_user_data_dir();
		default:
			return "";
	}
}

String DirAccess::_get_root_string() const {
	switch (_access_type) {
		case ACCESS_RESOURCES:
			return "res://";
		case ACCESS_USERDATA:
			return "user://";
		default:
			return "";
	}
}

int DirAccess::get_current_drive() {
	String path = get_current_dir().to_lower();
	for (int i = 0; i < get_drive_count(); i++) {
		String d = get_drive(i).to_lower();
		if (path.begins_with(d)) {
			return i;
		}
	}

	return 0;
}

bool DirAccess::drives_are_shortcuts() {
	return false;
}

static Error _erase_recursive(DirAccess *in_dir_arg) {
	List<String> dirs;
	List<String> files;

	in_dir_arg->list_dir_begin();
	String n = in_dir_arg->get_next();
	while (!n.is_empty()) {
		if (n != "." && n != "..") {
			if (in_dir_arg->current_is_dir() && !in_dir_arg->is_link(n)) {
				dirs.push_back(n);
			} else {
				files.push_back(n);
			}
		}

		n = in_dir_arg->get_next();
	}

	in_dir_arg->list_dir_end();

	for (const String &E : dirs) {
		Error err = in_dir_arg->change_dir(E);
		if (err == OK) {
			err = _erase_recursive(in_dir_arg);
			if (err) {
				in_dir_arg->change_dir("..");
				return err;
			}
			err = in_dir_arg->change_dir("..");
			if (err) {
				return err;
			}
			err = in_dir_arg->remove(in_dir_arg->get_current_dir().path_join(E));
			if (err) {
				return err;
			}
		} else {
			return err;
		}
	}

	for (const String &E : files) {
		RETURN_IF_ERROR(in_dir_arg->remove(in_dir_arg->get_current_dir().path_join(E)));
	}

	return OK;
}

Error DirAccess::erase_contents_recursive() {
	return _erase_recursive(this);
}

Error DirAccess::make_dir_recursive(const String &in_dir_arg) {
	if (in_dir_arg.length() < 1) {
		return OK;
	}

	String full_dir;

	if (in_dir_arg.is_relative_path()) {
		//append current
		full_dir = get_current_dir().path_join(in_dir_arg);

	} else {
		full_dir = in_dir_arg;
	}

	full_dir = full_dir.replace_char('\\', '/');

	String base;

	if (full_dir.begins_with("res://")) {
		base = "res://";
	} else if (full_dir.begins_with("user://")) {
		base = "user://";
	} else if (full_dir.is_network_share_path()) {
		int pos = full_dir.find_char('/', 2);
		RETURN_VALUE_IF(pos < 0, ERR_INVALID_PARAMETER);
		pos = full_dir.find_char('/', pos + 1);
		RETURN_VALUE_IF(pos < 0, ERR_INVALID_PARAMETER);
		base = full_dir.substr(0, pos + 1);
	} else if (full_dir.begins_with("/")) {
		base = "/";
	} else if (full_dir.contains(":/")) {
		base = full_dir.substr(0, full_dir.find(":/") + 2);
	} else {
		RETURN_VALUE_AFTER_ERROR(ERR_INVALID_PARAMETER);
	}

	full_dir = full_dir.replace_first(base, "").simplify_path();

	Vector<String> subdirs = full_dir.split("/");

	String curpath = base;
	for (int i = 0; i < subdirs.size(); i++) {
		curpath = curpath.path_join(subdirs[i]);
		Error err = make_dir(curpath);
		if (err != OK && err != ERR_ALREADY_EXISTS) {
			RETURN_VALUE_AFTER_ERROR_MSG(err, vformat("Could not create directory: '%s'.", curpath));
		}
	}

	return OK;
}

DirAccess::AccessType DirAccess::get_access_type() const {
	return _access_type;
}

String DirAccess::fix_path(const String &in_path) const {
	switch (_access_type) {
		case ACCESS_RESOURCES: {
			if (ProjectSettings::get_singleton()) {
				if (in_path.begins_with("res://")) {
					String resource_path = ProjectSettings::get_singleton()->get_resource_path();
					if (!resource_path.is_empty()) {
						return in_path.replace_first("res:/", resource_path);
					}
					return in_path.replace_first("res://", "");
				}
			}

		} break;
		case ACCESS_USERDATA: {
			if (in_path.begins_with("user://")) {
				String data_dir = OS::get_singleton()->get_user_data_dir();
				if (!data_dir.is_empty()) {
					return in_path.replace_first("user:/", data_dir);
				}
				return in_path.replace_first("user://", "");
			}

		} break;
		case ACCESS_FILESYSTEM: {
			return in_path;
		} break;
		case ACCESS_MAX:
			break; // Can't happen, but silences warning
	}

	return in_path;
}

DirAccess::CreateFunc DirAccess::create_func[ACCESS_MAX] = { nullptr, nullptr, nullptr };

Ref<DirAccess> DirAccess::create_for_path(const String &in_path) {
	Ref<DirAccess> da;
	if (in_path.begins_with("res://")) {
		da = create(ACCESS_RESOURCES);
	} else if (in_path.begins_with("user://")) {
		da = create(ACCESS_USERDATA);
	} else {
		da = create(ACCESS_FILESYSTEM);
	}

	return da;
}

Ref<DirAccess> DirAccess::open(const String &in_path, Error *out_error_arg) {
	Ref<DirAccess> da = create_for_path(in_path);
	RETURN_VALUE_IF_MSG(da.is_null(), nullptr, vformat("Cannot create DirAccess for path '%s'.", in_path));
	Error err = da->change_dir(in_path);
	if (out_error_arg) {
		*out_error_arg = err;
	}
	if (err != OK) {
		return nullptr;
	}

	return da;
}

Ref<DirAccess> DirAccess::_open(const String &in_path) {
	Error err = OK;
	Ref<DirAccess> da = open(in_path, &err);
	last_dir_open_error = err;
	if (err) {
		return Ref<DirAccess>();
	}
	return da;
}

int DirAccess::_get_drive_count() {
	Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	return d->get_drive_count();
}

String DirAccess::_get_drive_name(int in_idx_arg) {
	Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	return d->get_drive(in_idx_arg);
}

String DirAccess::_get_drive_label(int in_idx_arg) {
	Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	return d->get_drive_label(in_idx_arg);
}

Error DirAccess::make_dir_absolute(const String &in_dir_arg) {
	Ref<DirAccess> d = DirAccess::create_for_path(in_dir_arg);
	return d->make_dir(in_dir_arg);
}

Error DirAccess::make_dir_recursive_absolute(const String &in_dir_arg) {
	Ref<DirAccess> d = DirAccess::create_for_path(in_dir_arg);
	return d->make_dir_recursive(in_dir_arg);
}

bool DirAccess::dir_exists_absolute(const String &in_dir_arg) {
	Ref<DirAccess> d = DirAccess::create_for_path(in_dir_arg);
	return d->dir_exists(in_dir_arg);
}

Error DirAccess::copy_absolute(const String &in_from, const String &in_to, int in_chmod_flags) {
	Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	// Support copying from res:// to user:// etc.
	String from = ProjectSettings::get_singleton()->globalize_path(in_from);
	String to = ProjectSettings::get_singleton()->globalize_path(in_to);
	return d->copy(from, to, in_chmod_flags);
}

Error DirAccess::rename_absolute(const String &in_from, const String &in_to) {
	Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	String from = ProjectSettings::get_singleton()->globalize_path(in_from);
	String to = ProjectSettings::get_singleton()->globalize_path(in_to);
	return d->rename(from, to);
}

Error DirAccess::remove_absolute(const String &in_path) {
	Ref<DirAccess> d = DirAccess::create_for_path(in_path);
	return d->remove(in_path);
}

Ref<DirAccess> DirAccess::create(AccessType in_access) {
	Ref<DirAccess> da = create_func[in_access] ? create_func[in_access]() : nullptr;
	if (da.is_valid()) {
		da->_access_type = in_access;

		// for ACCESS_RESOURCES and ACCESS_FILESYSTEM, current_dir already defaults to where game was started
		// in case current directory is force changed elsewhere for ACCESS_RESOURCES
		if (in_access == ACCESS_RESOURCES) {
			da->change_dir("res://");
		} else if (in_access == ACCESS_USERDATA) {
			da->change_dir("user://");
		}
	}

	return da;
}

Ref<DirAccess> DirAccess::create_temp(const String &in_prefix, bool in_keep, Error *out_error_arg) {
	const String ERROR_COMMON_PREFIX = "Error while creating temporary directory";

	if (!in_prefix.is_empty() && !in_prefix.is_valid_filename()) {
		*out_error_arg = ERR_FILE_BAD_PATH;
		RETURN_VALUE_AFTER_ERROR_MSG(Ref<DirAccess>(), vformat(R"(%s: "%s" is not a valid prefix.)", ERROR_COMMON_PREFIX, in_prefix));
	}

	Ref<DirAccess> dir_access = DirAccess::open(OS::get_singleton()->get_temp_path());

	uint32_t suffix_i = 0;
	String path;
	while (true) {
		String datetime = Time::get_singleton()->get_datetime_string_from_system().remove_chars("-T:");
		datetime += itos(Time::get_singleton()->get_ticks_usec());
		String suffix = datetime + (suffix_i > 0 ? itos(suffix_i) : "");
		path = (in_prefix.is_empty() ? "" : in_prefix + "-") + suffix;
		if (!path.is_valid_filename()) {
			*out_error_arg = ERR_FILE_BAD_PATH;
			return Ref<DirAccess>();
		}
		if (!DirAccess::exists(path)) {
			break;
		}
		suffix_i += 1;
	}

	Error err = dir_access->make_dir(path);
	if (err != OK) {
		*out_error_arg = err;
		RETURN_VALUE_AFTER_ERROR_MSG(Ref<DirAccess>(), vformat(R"(%s: "%s" couldn't create directory "%s".)", ERROR_COMMON_PREFIX, path));
	}
	err = dir_access->change_dir(path);
	if (err != OK) {
		*out_error_arg = err;
		return Ref<DirAccess>();
	}

	dir_access->_is_temp = true;
	dir_access->_temp_keep_after_free = in_keep;
	dir_access->_temp_path = dir_access->get_current_dir();

	*out_error_arg = OK;
	return dir_access;
}

Ref<DirAccess> DirAccess::_create_temp(const String &in_prefix, bool in_keep) {
	return create_temp(in_prefix, in_keep, &last_dir_open_error);
}

void DirAccess::_delete_temp() {
	if (!_is_temp || _temp_keep_after_free) {
		return;
	}

	if (!DirAccess::exists(_temp_path)) {
		return;
	}

	Error err;
	{
		Ref<DirAccess> dir_access = DirAccess::open(_temp_path, &err);
		if (err != OK) {
			return;
		}
		err = dir_access->erase_contents_recursive();
		if (err != OK) {
			return;
		}
	}

	DirAccess::remove_absolute(_temp_path);
}

Error DirAccess::get_open_error() {
	return last_dir_open_error;
}

String DirAccess::get_full_path(const String &in_path, AccessType in_access) {
	Ref<DirAccess> d = DirAccess::create(in_access);
	if (d.is_null()) {
		return in_path;
	}

	d->change_dir(in_path);
	String full = d->get_current_dir();
	return full;
}

Error DirAccess::copy(const String &in_from, const String &in_to, int in_chmod_flags) {
	RETURN_VALUE_IF_MSG(in_from == in_to, ERR_INVALID_PARAMETER, "Source and destination path are equal.");

	//printf("copy %s -> %s\n",in_from.ascii().get_data(),in_to.ascii().get_data());
	Error err;
	{
		Ref<FileAccess> fsrc = FileAccess::open(in_from, FileAccess::READ, &err);
		RETURN_VALUE_IF_MSG(err != OK, err, vformat("Failed to open '%s'.", in_from));

		Ref<FileAccess> fdst = FileAccess::open(in_to, FileAccess::WRITE, &err);
		RETURN_VALUE_IF_MSG(err != OK, err, vformat("Failed to open '%s'.", in_to));

		const size_t copy_buffer_limit = 65536; // 64 KB

		fsrc->seek_end(0);
		uint64_t size = fsrc->get_position();
		fsrc->seek(0);
		err = OK;
		size_t buffer_size = MIN(size * sizeof(uint8_t), copy_buffer_limit);
		LocalVector<uint8_t> buffer;
		buffer.resize(buffer_size);
		while (size > 0) {
			if (fsrc->get_error() != OK) {
				err = fsrc->get_error();
				break;
			}
			if (fdst->get_error() != OK) {
				err = fdst->get_error();
				break;
			}

			int bytes_read = fsrc->get_buffer(buffer.ptr(), buffer_size);
			if (bytes_read <= 0) {
				err = FAILED;
				break;
			}
			fdst->store_buffer(buffer.ptr(), bytes_read);

			size -= bytes_read;
		}
	}

	if (err == OK && in_chmod_flags != -1) {
		err = FileAccess::set_unix_permissions(in_to, in_chmod_flags);
		// If running on a platform with no chmod support (i.e., Windows), don't fail
		if (err == ERR_UNAVAILABLE) {
			err = OK;
		}
	}

	return err;
}

// Changes dir for the current scope, returning back to the original dir
// when scope exits
class DirChanger {
	DirAccess *da;
	String original_dir;

public:
	DirChanger(DirAccess *in_da, const String &in_dir_arg) :
			da(in_da),
			original_dir(in_da->get_current_dir()) {
		in_da->change_dir(in_dir_arg);
	}

	~DirChanger() {
		da->change_dir(original_dir);
	}
};

Error DirAccess::_copy_dir(Ref<DirAccess> &in_target_da, const String &in_to, int in_chmod_flags, bool in_copy_links) {
	List<String> dirs;

	list_dir_begin();
	String n = get_next();
	while (!n.is_empty()) {
		if (n != "." && n != "..") {
			if (in_copy_links && is_link(get_current_dir().path_join(n))) {
				Error err = in_target_da->create_link(read_link(get_current_dir().path_join(n)), in_to + n);
				if (err) {
					PRINT_ERROR(vformat("Failed to copy symlink \"%s\".", n));
				}
			} else if (current_is_dir()) {
				dirs.push_back(n);
			} else {
				const String &rel_path = n;
				if (!n.is_relative_path()) {
					list_dir_end();
					RETURN_VALUE_AFTER_ERROR_MSG(ERR_BUG, vformat("BUG: \"%s\" is not a relative path.", n));
				}
				Error err = copy(get_current_dir().path_join(n), in_to + rel_path, in_chmod_flags);
				if (err) {
					list_dir_end();
					RETURN_VALUE_AFTER_ERROR_MSG(err, vformat("Failed to copy file \"%s\".", n));
				}
			}
		}

		n = get_next();
	}

	list_dir_end();

	for (const String &rel_path : dirs) {
		String target_dir = in_to + rel_path;
		if (!in_target_da->dir_exists(target_dir)) {
			Error err = in_target_da->make_dir(target_dir);
			RETURN_VALUE_IF_MSG(err != OK, err, vformat("Cannot create directory '%s'.", target_dir));
		}

		Error err = change_dir(rel_path);
		RETURN_VALUE_IF_MSG(err != OK, err, vformat("Cannot change current directory to '%s'.", rel_path));

		err = _copy_dir(in_target_da, in_to + rel_path + "/", in_chmod_flags, in_copy_links);
		if (err) {
			change_dir("..");
			RETURN_VALUE_AFTER_ERROR_MSG(err, "Failed to copy recursively.");
		}
		err = change_dir("..");
		RETURN_VALUE_IF_MSG(err != OK, err, "Failed to go back.");
	}

	return OK;
}

Error DirAccess::copy_dir(const String &in_from, String in_to, int in_chmod_flags, bool in_copy_links) {
	RETURN_VALUE_IF_MSG(!dir_exists(in_from), ERR_FILE_NOT_FOUND, "Source directory doesn't exist.");

	Ref<DirAccess> target_da = DirAccess::create_for_path(in_to);
	RETURN_VALUE_IF_MSG(target_da.is_null(), ERR_CANT_CREATE, vformat("Cannot create DirAccess for path '%s'.", in_to));

	if (!target_da->dir_exists(in_to)) {
		Error err = target_da->make_dir_recursive(in_to);
		RETURN_VALUE_IF_MSG(err != OK, err, vformat("Cannot create directory '%s'.", in_to));
	}

	if (!in_to.ends_with("/")) {
		in_to = in_to + "/";
	}

	DirChanger dir_changer(this, in_from);
	Error err = _copy_dir(target_da, in_to, in_chmod_flags, in_copy_links);

	return err;
}

bool DirAccess::exists(const String &in_dir_arg) {
	Ref<DirAccess> da = DirAccess::create_for_path(in_dir_arg);
	return da->change_dir(in_dir_arg) == OK;
}

PackedStringArray DirAccess::get_files() {
	return _get_contents(false);
}

PackedStringArray DirAccess::get_files_at(const String &in_path) {
	Ref<DirAccess> da = DirAccess::open(in_path);
	RETURN_VALUE_IF_MSG(da.is_null(), PackedStringArray(), vformat("Couldn't open directory at path \"%s\".", in_path));
	return da->get_files();
}

PackedStringArray DirAccess::get_directories() {
	return _get_contents(true);
}

PackedStringArray DirAccess::get_directories_at(const String &in_path) {
	Ref<DirAccess> da = DirAccess::open(in_path);
	RETURN_VALUE_IF_MSG(da.is_null(), PackedStringArray(), vformat("Couldn't open directory at path \"%s\".", in_path));
	return da->get_directories();
}

PackedStringArray DirAccess::_get_contents(bool in_directories) {
	PackedStringArray ret;

	list_dir_begin();
	String s = _get_next();
	while (!s.is_empty()) {
		if (current_is_dir() == in_directories) {
			ret.append(s);
		}
		s = _get_next();
	}

	ret.sort();
	return ret;
}

String DirAccess::_get_next() {
	String next = get_next();
	while (!next.is_empty() && ((!include_navigational && (next == "." || next == "..")) || (!include_hidden && current_is_hidden()))) {
		next = get_next();
	}
	return next;
}

void DirAccess::set_include_navigational(bool in_enable) {
	include_navigational = in_enable;
}

bool DirAccess::get_include_navigational() const {
	return include_navigational;
}

void DirAccess::set_include_hidden(bool in_enable) {
	include_hidden = in_enable;
}

bool DirAccess::get_include_hidden() const {
	return include_hidden;
}

bool DirAccess::is_case_sensitive(const String &in_path) const {
	return true;
}

bool DirAccess::is_equivalent(const String &in_path_a, const String &in_path_b) const {
	return in_path_a == in_path_b;
}

void DirAccess::register_members() {
	ClassRegistry::bind_static_method("DirAccess", D_METHOD("open", "path"), &DirAccess::_open);
	ClassRegistry::bind_static_method("DirAccess", D_METHOD("get_open_error"), &DirAccess::get_open_error);
	ClassRegistry::bind_static_method("DirAccess", D_METHOD("create_temp", "prefix", "keep"), &DirAccess::_create_temp, DEFVAL(""), DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("list_dir_begin"), &DirAccess::list_dir_begin);
	ClassRegistry::bind_method(D_METHOD("get_next"), &DirAccess::_get_next);
	ClassRegistry::bind_method(D_METHOD("current_is_dir"), &DirAccess::current_is_dir);
	ClassRegistry::bind_method(D_METHOD("list_dir_end"), &DirAccess::list_dir_end);
	ClassRegistry::bind_method(D_METHOD("get_files"), &DirAccess::get_files);
	ClassRegistry::bind_static_method("DirAccess", D_METHOD("get_files_at", "path"), &DirAccess::get_files_at);
	ClassRegistry::bind_method(D_METHOD("get_directories"), &DirAccess::get_directories);
	ClassRegistry::bind_static_method("DirAccess", D_METHOD("get_directories_at", "path"), &DirAccess::get_directories_at);
	ClassRegistry::bind_static_method("DirAccess", D_METHOD("get_drive_count"), &DirAccess::_get_drive_count);
	ClassRegistry::bind_static_method("DirAccess", D_METHOD("get_drive_name", "idx"), &DirAccess::_get_drive_name);
	ClassRegistry::bind_static_method("DirAccess", D_METHOD("get_drive_label", "idx"), &DirAccess::_get_drive_label);
	ClassRegistry::bind_method(D_METHOD("get_current_drive"), &DirAccess::get_current_drive);
	ClassRegistry::bind_method(D_METHOD("change_dir", "to_dir"), &DirAccess::change_dir);
	ClassRegistry::bind_method(D_METHOD("get_current_dir", "include_drive"), &DirAccess::get_current_dir, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("make_dir", "path"), &DirAccess::make_dir);
	ClassRegistry::bind_static_method("DirAccess", D_METHOD("make_dir_absolute", "path"), &DirAccess::make_dir_absolute);
	ClassRegistry::bind_method(D_METHOD("make_dir_recursive", "path"), &DirAccess::make_dir_recursive);
	ClassRegistry::bind_static_method("DirAccess", D_METHOD("make_dir_recursive_absolute", "path"), &DirAccess::make_dir_recursive_absolute);
	ClassRegistry::bind_method(D_METHOD("file_exists", "path"), &DirAccess::file_exists);
	ClassRegistry::bind_method(D_METHOD("dir_exists", "path"), &DirAccess::dir_exists);
	ClassRegistry::bind_static_method("DirAccess", D_METHOD("dir_exists_absolute", "path"), &DirAccess::dir_exists_absolute);
	ClassRegistry::bind_method(D_METHOD("get_space_left"), &DirAccess::get_space_left);
	ClassRegistry::bind_method(D_METHOD("copy", "from", "to", "chmod_flags"), &DirAccess::copy, DEFVAL(-1));
	ClassRegistry::bind_static_method("DirAccess", D_METHOD("copy_absolute", "from", "to", "chmod_flags"), &DirAccess::copy_absolute, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("rename", "from", "to"), &DirAccess::rename);
	ClassRegistry::bind_static_method("DirAccess", D_METHOD("rename_absolute", "from", "to"), &DirAccess::rename_absolute);
	ClassRegistry::bind_method(D_METHOD("remove", "path"), &DirAccess::remove);
	ClassRegistry::bind_static_method("DirAccess", D_METHOD("remove_absolute", "path"), &DirAccess::remove_absolute);

	ClassRegistry::bind_method(D_METHOD("is_link", "path"), &DirAccess::is_link);
	ClassRegistry::bind_method(D_METHOD("read_link", "path"), &DirAccess::read_link);
	ClassRegistry::bind_method(D_METHOD("create_link", "source", "target"), &DirAccess::create_link);

	ClassRegistry::bind_method(D_METHOD("is_bundle", "path"), &DirAccess::is_bundle);

	ClassRegistry::bind_method(D_METHOD("set_include_navigational", "enable"), &DirAccess::set_include_navigational);
	ClassRegistry::bind_method(D_METHOD("get_include_navigational"), &DirAccess::get_include_navigational);
	ClassRegistry::bind_method(D_METHOD("set_include_hidden", "enable"), &DirAccess::set_include_hidden);
	ClassRegistry::bind_method(D_METHOD("get_include_hidden"), &DirAccess::get_include_hidden);

	ClassRegistry::bind_method(D_METHOD("get_filesystem_type"), &DirAccess::get_filesystem_type);

	ClassRegistry::bind_method(D_METHOD("is_case_sensitive", "path"), &DirAccess::is_case_sensitive);
	ClassRegistry::bind_method(D_METHOD("is_equivalent", "path_a", "path_b"), &DirAccess::is_equivalent);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "include_navigational"), "set_include_navigational", "get_include_navigational");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "include_hidden"), "set_include_hidden", "get_include_hidden");
}

DirAccess::~DirAccess() {
	_delete_temp();
}

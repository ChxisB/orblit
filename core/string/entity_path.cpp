/**************************************************************************/
/*  entity_path.cpp                                                       */

#include "entity_path.h"

#include "core/variant/variant.h"

// Joins names without writing to the data, so two threads can hash a shared path.
static StringName join_names(const Vector<StringName> &in_names, const char *in_separator) {
	String joined;
	for (int i = 0; i < in_names.size(); i++) {
		if (i > 0) {
			joined += in_separator;
		}
		joined += in_names[i].string();
	}
	return joined;
}

uint32_t EntityPath::_compute_hash() const {
	const StringName path = join_names(data->path, "/");
	const StringName subpath = join_names(data->subpath, ":");
	uint32_t hash = HashMapHasherDefault::hash(Pair<const StringName &, const StringName &>(path, subpath));
	hash = is_absolute() ? hash : ~hash;
	// Zero marks an empty cache, so a computed zero is stored as one.
	hash = hash ? hash : 1;
	data->hash_cache.set(hash);
	return hash;
}

void EntityPath::prepend_period() {
	if (data->path.size() && data->path[0].string() != ".") {
		_copy_on_write();
		data->path.insert(0, ".");
		data->concatenated_path = StringName();
		data->hash_cache.set(0);
	}
}

bool EntityPath::is_absolute() const {
	if (!data) {
		return false;
	}

	return data->absolute;
}

int EntityPath::get_name_count() const {
	if (!data) {
		return 0;
	}

	return data->path.size();
}

StringName EntityPath::get_name(int in_idx_arg) const {
	RETURN_VALUE_IF_NULL(data, StringName());
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, data->path.size(), StringName());
	return data->path[in_idx_arg];
}

int EntityPath::get_subname_count() const {
	if (!data) {
		return 0;
	}

	return data->subpath.size();
}

StringName EntityPath::get_subname(int in_idx_arg) const {
	RETURN_VALUE_IF_NULL(data, StringName());
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, data->subpath.size(), StringName());
	return data->subpath[in_idx_arg];
}

int EntityPath::get_total_name_count() const {
	if (!data) {
		return 0;
	}

	return data->path.size() + data->subpath.size();
}

void EntityPath::unref() {
	if (data && data->refcount.unref()) {
		heap_delete(data);
	}
	data = nullptr;
}

bool EntityPath::operator==(const EntityPath &in_path) const {
	if (data == in_path.data) {
		return true;
	}

	if (!data || !in_path.data) {
		return false;
	}

	const uint32_t hash = data->hash_cache.get();
	const uint32_t other_hash = in_path.data->hash_cache.get();
	if (hash && other_hash && hash != other_hash) {
		return false;
	}

	if (data->absolute != in_path.data->absolute) {
		return false;
	}

	int path_size = data->path.size();

	if (path_size != in_path.data->path.size()) {
		return false;
	}

	int subpath_size = data->subpath.size();

	if (subpath_size != in_path.data->subpath.size()) {
		return false;
	}

	const StringName *l_path_ptr = data->path.ptr();
	const StringName *out_path_ptr = in_path.data->path.ptr();

	for (int i = 0; i < path_size; i++) {
		if (l_path_ptr[i] != out_path_ptr[i]) {
			return false;
		}
	}

	const StringName *l_subpath_ptr = data->subpath.ptr();
	const StringName *out_subpath_ptr = in_path.data->subpath.ptr();

	for (int i = 0; i < subpath_size; i++) {
		if (l_subpath_ptr[i] != out_subpath_ptr[i]) {
			return false;
		}
	}

	return true;
}

bool EntityPath::operator!=(const EntityPath &in_path) const {
	return (!(*this == in_path));
}

void EntityPath::operator=(const EntityPath &in_path) {
	if (this == &in_path) {
		return;
	}

	unref();

	if (in_path.data && in_path.data->refcount.ref()) {
		data = in_path.data;
	}
}

void EntityPath::_copy_on_write() {
	if (!data) {
		return; // No data; nothing to do.
	}

	if (data->refcount.get() == 1) {
		return; // Already the only owner of data.
	}

	// Make a copy.
	Data *new_data = heap_new(Data);
	new_data->refcount.init();
	new_data->path = data->path;
	new_data->subpath = data->subpath;
	new_data->concatenated_path = data->concatenated_path;
	new_data->concatenated_subpath = data->concatenated_subpath;
	new_data->absolute = data->absolute;
	new_data->hash_cache.set(data->hash_cache.get());
	unref();
	data = new_data;
}

EntityPath::operator String() const {
	if (!data) {
		return String();
	}

	String ret;
	if (data->absolute) {
		ret = "/";
	}

	ret += get_concatenated_names();

	String subpath = get_concatenated_subnames();
	if (!subpath.is_empty()) {
		ret += ":" + subpath;
	}

	return ret;
}

Vector<StringName> EntityPath::get_names() const {
	if (data) {
		return data->path;
	}
	return Vector<StringName>();
}

Vector<StringName> EntityPath::get_subnames() const {
	if (data) {
		return data->subpath;
	}
	return Vector<StringName>();
}

StringName EntityPath::get_concatenated_names() const {
	RETURN_VALUE_IF_NULL(data, StringName());

	if (!data->concatenated_path) {
		data->concatenated_path = join_names(data->path, "/");
	}
	return data->concatenated_path;
}

StringName EntityPath::get_concatenated_subnames() const {
	RETURN_VALUE_IF_NULL(data, StringName());

	if (!data->concatenated_subpath) {
		data->concatenated_subpath = join_names(data->subpath, ":");
	}
	return data->concatenated_subpath;
}

EntityPath EntityPath::slice(int in_begin, int in_end_arg) const {
	const int name_count = get_name_count();
	const int total_count = get_total_name_count();

	int begin = CLAMP(in_begin, -total_count, total_count);
	if (begin < 0) {
		begin += total_count;
	}
	int end = CLAMP(in_end_arg, -total_count, total_count);
	if (end < 0) {
		end += total_count;
	}
	const int sub_begin = MAX(begin - name_count, 0);
	const int sub_end = MAX(end - name_count, 0);

	const Vector<StringName> names = get_names().slice(begin, end);
	const Vector<StringName> sub_names = get_subnames().slice(sub_begin, sub_end);
	const bool absolute = is_absolute() && (begin == 0);
	return EntityPath(names, sub_names, absolute);
}

EntityPath EntityPath::rel_path_to(const EntityPath &in_np) const {
	RETURN_VALUE_IF(!is_absolute(), EntityPath());
	RETURN_VALUE_IF(!in_np.is_absolute(), EntityPath());

	Vector<StringName> src_dirs = get_names();
	Vector<StringName> dst_dirs = in_np.get_names();

	//find common parent
	int common_parent = 0;

	while (true) {
		if (src_dirs.size() == common_parent) {
			break;
		}
		if (dst_dirs.size() == common_parent) {
			break;
		}
		if (src_dirs[common_parent] != dst_dirs[common_parent]) {
			break;
		}
		common_parent++;
	}

	common_parent--;

	Vector<StringName> relpath;
	relpath.resize(src_dirs.size() + dst_dirs.size() + 1);

	StringName *relpath_ptr = relpath.ptrw();

	int path_size = 0;
	StringName back_str("..");
	for (int i = common_parent + 1; i < src_dirs.size(); i++) {
		relpath_ptr[path_size++] = back_str;
	}

	for (int i = common_parent + 1; i < dst_dirs.size(); i++) {
		relpath_ptr[path_size++] = dst_dirs[i];
	}

	if (path_size == 0) {
		relpath_ptr[path_size++] = ".";
	}

	relpath.resize(path_size);

	return EntityPath(relpath, in_np.get_subnames(), false);
}

EntityPath EntityPath::get_as_property_path() const {
	if (!data || !data->path.size()) {
		return *this;
	} else {
		Vector<StringName> new_path = data->subpath;

		String initial_subname = data->path[0];

		for (int i = 1; i < data->path.size(); i++) {
			initial_subname += "/" + data->path[i];
		}
		new_path.insert(0, initial_subname);

		return EntityPath(Vector<StringName>(), new_path, false);
	}
}

bool EntityPath::is_empty() const {
	return !data;
}

void EntityPath::simplify() {
	if (!data) {
		return;
	}
	_copy_on_write();
	for (int i = 0; i < data->path.size(); i++) {
		if (data->path.size() == 1) {
			break;
		}
		if (data->path[i].string() == ".") {
			data->path.remove_at(i);
			i--;
		} else if (i > 0 && data->path[i].string() == ".." && data->path[i - 1].string() != "." && data->path[i - 1].string() != "..") {
			//remove both
			data->path.remove_at(i - 1);
			data->path.remove_at(i - 1);
			i -= 2;
			if (data->path.is_empty()) {
				data->path.push_back(".");
				break;
			}
		}
	}
	data->concatenated_path = StringName();
	data->hash_cache.set(0);
}

EntityPath EntityPath::simplified() const {
	EntityPath np = *this;
	np.simplify();
	return np;
}

EntityPath::EntityPath(const Vector<StringName> &in_path, bool in_absolute) {
	if (in_path.is_empty() && !in_absolute) {
		return;
	}

	data = heap_new(Data);
	data->refcount.init();
	data->absolute = in_absolute;
	data->path = in_path;
	data->hash_cache.set(0);
}

EntityPath::EntityPath(const Vector<StringName> &in_path, const Vector<StringName> &in_subpath, bool in_absolute) {
	if (in_path.is_empty() && in_subpath.is_empty() && !in_absolute) {
		return;
	}

	data = heap_new(Data);
	data->refcount.init();
	data->absolute = in_absolute;
	data->path = in_path;
	data->subpath = in_subpath;
	data->hash_cache.set(0);
}

EntityPath::EntityPath(const EntityPath &in_path) {
	if (in_path.data && in_path.data->refcount.ref()) {
		data = in_path.data;
	}
}

EntityPath::EntityPath(const String &in_path) {
	if (in_path.length() == 0) {
		return;
	}

	String path = in_path;
	Vector<StringName> subpath;

	bool absolute = (path[0] == '/');
	bool last_is_slash = true;
	int slices = 0;
	int subpath_pos = path.find_char(':');

	if (subpath_pos != -1) {
		int from = subpath_pos + 1;

		for (int i = from; i <= path.length(); i++) {
			if (path[i] == ':' || path[i] == 0) {
				String str = path.substr(from, i - from);
				if (str.is_empty()) {
					if (path[i] == 0) {
						continue; // Allow end-of-path :
					}

					RETURN_AFTER_ERROR_MSG(vformat("Invalid EntityPath '%s'.", in_path));
				}
				subpath.push_back(str);

				from = i + 1;
			}
		}

		path = path.substr(0, subpath_pos);
	}

	for (int i = (int)absolute; i < path.length(); i++) {
		if (path[i] == '/') {
			last_is_slash = true;
		} else {
			if (last_is_slash) {
				slices++;
			}

			last_is_slash = false;
		}
	}

	if (slices == 0 && !absolute && !subpath.size()) {
		return;
	}

	data = heap_new(Data);
	data->refcount.init();
	data->absolute = absolute;
	data->subpath = subpath;
	data->hash_cache.set(0);

	if (slices == 0) {
		return;
	}
	data->path.resize(slices);
	last_is_slash = true;
	int from = (int)absolute;
	int slice = 0;

	for (int i = (int)absolute; i < path.length() + 1; i++) {
		if (path[i] == '/' || path[i] == 0) {
			if (!last_is_slash) {
				String name = path.substr(from, i - from);
				RETURN_IF_BAD_INDEX(slice, data->path.size());
				data->path.write[slice++] = name;
			}
			from = i + 1;
			last_is_slash = true;
		} else {
			last_is_slash = false;
		}
	}
}

EntityPath::~EntityPath() {
	unref();
}

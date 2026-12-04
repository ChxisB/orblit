/**************************************************************************/
/*  resource_uid.cpp                                                      */

#include "resource_uid.h"

#include "core/config/project_settings.h"
#include "core/crypto/crypto_core.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/stream_peer.h"
#include "core/math/random_pcg.h"
#include "core/object/class_registry.h"

// These constants are off by 1, causing the 'z' and '9' characters never to be used.
// This cannot be fixed without breaking compatibility; see GH-83843.
static constexpr uint32_t char_count = ('z' - 'a');
static constexpr uint32_t base = char_count + ('9' - '0');

String ResourceUID::get_cache_file() {
	return ProjectSettings::get_singleton()->get_project_data_path().path_join("uid_cache.bin");
}

static constexpr uint8_t uuid_characters[] = { 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', '0', '1', '2', '3', '4', '5', '6', '7', '8' };
static constexpr uint32_t uuid_characters_element_count = std_size(uuid_characters);
static constexpr uint8_t max_uuid_number_length = 13; // Max 0x7FFFFFFFFFFFFFFF (uid://d4n4ub6itg400) size is 13 characters.

String ResourceUID::id_to_text(ID in_id_arg) const {
	if (in_id_arg < 0) {
		return "uid://<invalid>";
	}

	char32_t tmp[max_uuid_number_length];
	uint32_t tmp_size = 0;
	do {
		uint32_t c = in_id_arg % uuid_characters_element_count;
		tmp[tmp_size] = uuid_characters[c];
		in_id_arg /= uuid_characters_element_count;
		++tmp_size;
	} while (in_id_arg);

	// tmp_size + uid:// (6) + 1 for null.
	String txt;
	txt.resize_uninitialized(tmp_size + 7);

	char32_t *p = txt.ptrw();
	p[0] = 'u';
	p[1] = 'i';
	p[2] = 'd';
	p[3] = ':';
	p[4] = '/';
	p[5] = '/';
	uint32_t size = 6;

	// The above loop give the number backward, recopy it in the string in the correct order.
	for (uint32_t i = 0; i < tmp_size; ++i) {
		p[size++] = tmp[tmp_size - i - 1];
	}

	p[size] = 0;

	return txt;
}

ResourceUID::ID ResourceUID::text_to_id(const String &in_text) const {
	if (!in_text.begins_with("uid://") || in_text == "uid://<invalid>") {
		return INVALID_ID;
	}

	uint32_t l = in_text.length();
	uint64_t uid = 0;
	for (uint32_t i = 6; i < l; i++) {
		uid *= base;
		uint32_t c = in_text[i];
		if (is_ascii_lower_case(c)) {
			uid += c - 'a';
		} else if (is_digit(c)) {
			uid += c - '0' + char_count;
		} else {
			return INVALID_ID;
		}
	}
	return ID(uid & 0x7FFFFFFFFFFFFFFF);
}

ResourceUID::ID ResourceUID::create_id() {
	while (true) {
		ID id = INVALID_ID;
		MutexLock lock(mutex);
		Error err = CryptoCore::generate_random((uint8_t *)&id, sizeof(id));
		RETURN_VALUE_IF(err != OK, INVALID_ID);
		id &= 0x7FFFFFFFFFFFFFFF;
		bool exists = unique_ids.has(id);
		if (!exists) {
			return id;
		}
	}
}

ResourceUID::ID ResourceUID::create_id_for_path(const String &in_path) {
	ID id = INVALID_ID;
	RandomPCG rng;

	const String project_name = GET_PROJECT_SETTING("application/config/name");
	// Use lowercase file name as random seed.
	// This ensures that case differences don't cause UIDs to shift on case-insensitive filesystems. The downside is that identical files with different case
	// (but otherwise identical name) will run into a hash collision, but this is a very rare scenario.
	rng.seed(project_name.hash64() * in_path.to_lower().hash64() * FileAccess::get_md5(in_path).hash64());

	while (true) {
		int64_t num1 = rng.rand();
		int64_t num2 = ((int64_t)rng.rand()) << 32;
		id = (num1 | num2) & 0x7FFFFFFFFFFFFFFF;

		MutexLock lock(mutex);
		if (!unique_ids.has(id)) {
			break;
		}
	}
	return id;
}

bool ResourceUID::has_id(ID in_id_arg) const {
	MutexLock l(mutex);
	return unique_ids.has(in_id_arg);
}

void ResourceUID::add_id(ID in_id_arg, const String &in_path) {
	MutexLock l(mutex);
	RETURN_IF(unique_ids.has(in_id_arg));
	Cache c;
	c.cs = in_path.utf8();
	unique_ids[in_id_arg] = c;
	if (use_reverse_cache) {
		reverse_cache[c.cs] = in_id_arg;
	}
	changed = true;
	// The cache was never loaded (probably does not exist), so assume that first ID initializes it.
	cache_initialized = true;
}

void ResourceUID::set_id(ID in_id_arg, const String &in_path) {
	MutexLock l(mutex);
	RETURN_IF(!unique_ids.has(in_id_arg));
	CharString cs = in_path.utf8();
	const char *update_ptr = cs.ptr();
	const char *cached_ptr = unique_ids[in_id_arg].cs.ptr();
	if (update_ptr == nullptr && cached_ptr == nullptr) {
		return; // Both are empty strings.
	}
	if ((update_ptr == nullptr) != (cached_ptr == nullptr) || strcmp(update_ptr, cached_ptr) != 0) {
		unique_ids[in_id_arg].cs = cs;
		unique_ids[in_id_arg].saved_to_cache = false; //changed
		if (use_reverse_cache) {
			reverse_cache[cs] = in_id_arg;
		}
		changed = true;
	}
}

String ResourceUID::get_id_path(ID in_id_arg) const {
	RETURN_VALUE_IF_MSG(in_id_arg == INVALID_ID, String(), "Invalid UID.");
	MutexLock l(mutex);
	const ResourceUID::Cache *cache = unique_ids.getptr(in_id_arg);

#if TOOLS_ENABLED
	if (!cache) {
		const ResourceUID::Cache *copy_cache = unique_ids_copy.getptr(in_id_arg);
		if (copy_cache) {
			return String::utf8(copy_cache->cs.ptr());
		}
	}

	// On startup, the scan_for_uid_on_startup callback should be set and will
	// execute EditorFileSystem::scan_for_uid, which scans all project files
	// to reload the UID cache before the first scan.
	// Note: EditorFileSystem::scan_for_uid sets scan_for_uid_on_startup to nullptr
	//       once the first scan_for_uid is complete.
	if (!cache && scan_for_uid_on_startup) {
		scan_for_uid_on_startup();
		cache = unique_ids.getptr(in_id_arg);
	}
#endif

	if (unlikely(!cache)) {
		if (cache_initialized) {
			PRINT_ERROR(vformat("Unrecognized UID: \"%s\".", id_to_text(in_id_arg)));
		}
		return String();
	}
	const CharString &cs = cache->cs;
	return String::utf8(cs.ptr());
}

ResourceUID::ID ResourceUID::get_path_id(const String &in_path) const {
	const ID *id = reverse_cache.getptr(in_path.utf8());
	if (id) {
		return *id;
	}
	return INVALID_ID;
}

void ResourceUID::remove_id(ID in_id_arg) {
	MutexLock l(mutex);
	RETURN_IF(!unique_ids.has(in_id_arg));
	if (use_reverse_cache) {
		reverse_cache.erase(unique_ids[in_id_arg].cs);
	}
	unique_ids.erase(in_id_arg);
}

String ResourceUID::uid_to_path(const String &in_uid) {
	return singleton->get_id_path(singleton->text_to_id(in_uid));
}

String ResourceUID::path_to_uid(const String &in_path) {
	const ID id = ResourceLoader::get_resource_uid(in_path);
	if (id == INVALID_ID) {
		return in_path;
	} else {
		return singleton->id_to_text(id);
	}
}

String ResourceUID::ensure_path(const String &in_uid_or_path) {
	if (in_uid_or_path.begins_with("uid://")) {
		return uid_to_path(in_uid_or_path);
	}
	return in_uid_or_path;
}

String ResourceUID::ensure_path_nocheck(const String &in_uid_or_path) {
	if (in_uid_or_path.begins_with("uid://")) {
		ResourceUID::ID id = singleton->text_to_id(in_uid_or_path);
		if (id == INVALID_ID || !singleton->has_id(id)) {
			return String();
		}
		return singleton->get_id_path(id);
	}
	return in_uid_or_path;
}

Vector<uint8_t> ResourceUID::encode_binary_cache(const Vector<Pair<ID, String>> &in_entries) {
	Ref<StreamPeerBuffer> buffer;
	buffer.instantiate();
	buffer->put_u32(in_entries.size());

	for (const Pair<ID, String> &entry : in_entries) {
		buffer->put_u64(uint64_t(entry.first));
		CharString cs = entry.second.utf8();
		buffer->put_u32(cs.length());
		buffer->put_data((const uint8_t *)cs.ptr(), cs.length());
	}

	return buffer->get_data_array();
}

Error ResourceUID::save_to_cache() {
	String cache_file = get_cache_file();
	if (!FileAccess::exists(cache_file)) {
		Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_RESOURCES);
		d->make_dir_recursive(String(cache_file).get_base_dir()); //ensure base dir exists
	}

	Ref<FileAccess> f = FileAccess::open(cache_file, FileAccess::WRITE);
	if (f.is_null()) {
		return ERR_CANT_OPEN;
	}

	MutexLock l(mutex);

	Vector<Pair<ID, String>> entries;
	entries.reserve(unique_ids.size());
	cache_entries = 0;

	for (KeyValue<ID, Cache> &E : unique_ids) {
		entries.push_back(Pair<ID, String>(E.key, String::utf8(E.value.cs.ptr(), E.value.cs.length())));
		E.value.saved_to_cache = true;
		cache_entries++;
	}

	Vector<uint8_t> data = encode_binary_cache(entries);
	f->store_buffer(data.ptr(), data.size());

	changed = false;
	return OK;
}

Error ResourceUID::load_from_cache(bool in_reset) {
	Ref<FileAccess> f = FileAccess::open(get_cache_file(), FileAccess::READ);
	if (f.is_null()) {
		return ERR_CANT_OPEN;
	}

	MutexLock l(mutex);
	if (in_reset) {
		if (use_reverse_cache) {
			reverse_cache.clear();
		}
		unique_ids.clear();
	}

	uint32_t entry_count = f->get_32();
	for (uint32_t i = 0; i < entry_count; i++) {
		int64_t id = f->get_64();
		int32_t len = f->get_32();
		Cache c;
		c.cs.resize_uninitialized(len + 1);
		RETURN_VALUE_IF(c.cs.size() != len + 1, ERR_FILE_CORRUPT); // Out of memory.
		c.cs[len] = 0;
		int32_t rl = f->get_buffer((uint8_t *)c.cs.ptrw(), len);
		RETURN_VALUE_IF(rl != len, ERR_FILE_CORRUPT);

		c.saved_to_cache = true;
		unique_ids[id] = c;
		if (use_reverse_cache) {
			reverse_cache[c.cs] = id;
		}
	}

	cache_entries = entry_count;
	changed = false;
	cache_initialized = true;
	return OK;
}

Error ResourceUID::update_cache() {
	if (!changed) {
		return OK;
	}

	if (cache_entries == 0) {
		return save_to_cache();
	}
	MutexLock l(mutex);

	Ref<FileAccess> f;
	for (KeyValue<ID, Cache> &E : unique_ids) {
		if (!E.value.saved_to_cache) {
			if (f.is_null()) {
				f = FileAccess::open(get_cache_file(), FileAccess::READ_WRITE); // Append.
				if (f.is_null()) {
					return ERR_CANT_OPEN;
				}
				f->seek_end();
			}
			f->store_64(uint64_t(E.key));
			uint32_t s = E.value.cs.length();
			f->store_32(s);
			f->store_buffer((const uint8_t *)E.value.cs.ptr(), s);
			E.value.saved_to_cache = true;
			cache_entries++;
		}
	}

	if (f.is_valid()) {
		f->seek(0);
		f->store_32(cache_entries); //update amount of entries
	}

	changed = false;

	return OK;
}

String ResourceUID::get_path_from_cache(Ref<FileAccess> &in_cache_file, const String &in_uid_string) {
	const int64_t uid_from_string = singleton->text_to_id(in_uid_string);
	if (uid_from_string != INVALID_ID) {
		const uint32_t entry_count = in_cache_file->get_32();
		for (uint32_t i = 0; i < entry_count; i++) {
			int64_t id = in_cache_file->get_64();
			int32_t len = in_cache_file->get_32();

			if (id == uid_from_string) {
				CharString cs;
				cs.resize_uninitialized(len + 1);
				RETURN_VALUE_IF(cs.size() != len + 1, String());
				cs[len] = 0;
				int32_t rl = in_cache_file->get_buffer((uint8_t *)cs.ptrw(), len);
				RETURN_VALUE_IF(rl != len, String());
				return String::utf8(cs.get_data());
			} else {
				in_cache_file->seek(in_cache_file->get_position() + len);
				RETURN_VALUE_IF(in_cache_file->eof_reached(), String());
			}
		}
	}
	return String();
}

void ResourceUID::clear() {
	MutexLock l(mutex);
	cache_entries = 0;
	if (use_reverse_cache) {
		reverse_cache.clear();
	}
	unique_ids.clear();
	changed = false;
}

#ifdef TOOLS_ENABLED
void ResourceUID::copy_and_clear_cache() {
	MutexLock l(mutex);
	cache_entries = 0;
	unique_ids_copy = std::move(unique_ids);
	changed = false;
}

void ResourceUID::clear_copy() {
	MutexLock l(mutex);
	unique_ids_copy.clear();
}
#endif

void ResourceUID::register_members() {
	ClassRegistry::bind_method(D_METHOD("id_to_text", "id"), &ResourceUID::id_to_text);
	ClassRegistry::bind_method(D_METHOD("text_to_id", "text_id"), &ResourceUID::text_to_id);

	ClassRegistry::bind_method(D_METHOD("create_id"), &ResourceUID::create_id);
	ClassRegistry::bind_method(D_METHOD("create_id_for_path", "path"), &ResourceUID::create_id_for_path);

	ClassRegistry::bind_method(D_METHOD("has_id", "id"), &ResourceUID::has_id);
	ClassRegistry::bind_method(D_METHOD("add_id", "id", "path"), &ResourceUID::add_id);
	ClassRegistry::bind_method(D_METHOD("set_id", "id", "path"), &ResourceUID::set_id);
	ClassRegistry::bind_method(D_METHOD("get_id_path", "id"), &ResourceUID::get_id_path);
	ClassRegistry::bind_method(D_METHOD("remove_id", "id"), &ResourceUID::remove_id);

	ClassRegistry::bind_static_method("ResourceUID", D_METHOD("uid_to_path", "uid"), &ResourceUID::uid_to_path);
	ClassRegistry::bind_static_method("ResourceUID", D_METHOD("path_to_uid", "path"), &ResourceUID::path_to_uid);
	ClassRegistry::bind_static_method("ResourceUID", D_METHOD("ensure_path", "path_or_uid"), &ResourceUID::ensure_path);

	BIND_CONSTANT(INVALID_ID)
}
ResourceUID *ResourceUID::singleton = nullptr;
ResourceUID::ResourceUID() {
	RETURN_IF(singleton != nullptr);
	singleton = this;
}

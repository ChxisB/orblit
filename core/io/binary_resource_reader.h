/**************************************************************************/
/*  binary_resource_reader.h                                              */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/hash_set.h"
#include "core/io/file_access.h"
#include "core/io/missing_resource.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_uid.h"

#include <utility>

// How one load treats the resource cache and its dependencies.
struct BinaryLoadOptions {
	ResourceFormatLoader::CacheMode cache_mode = ResourceFormatLoader::CACHE_MODE_REUSE;
	ResourceFormatLoader::CacheMode external_cache_mode = ResourceFormatLoader::CACHE_MODE_REUSE;
	bool use_sub_threads = false;
	float *progress = nullptr;
	// Replaces the stored path of an external resource, for example after a move.
	HashMap<String, String> remaps;
};

// Reads one binary resource file. Open the file first with one of the open
// functions, then call load() or one of the list functions.
class BinaryResourceReader {
public:
	explicit BinaryResourceReader(const String &in_path, BinaryLoadOptions in_options = BinaryLoadOptions());

	// Reads the header only. Enough to learn the type and the UID.
	void open_header(const Ref<FileAccess> &in_file);
	// Reads the header and the tables. External paths follow their UIDs.
	void open_for_load(const Ref<FileAccess> &in_file);
	// Reads the header and the tables. External resources keep the UID they were saved with.
	void open_for_listing(const Ref<FileAccess> &in_file);

	[[nodiscard]] Error get_status() const { return status; }
	[[nodiscard]] const String &get_resource_type() const { return resource_type; }
	[[nodiscard]] ResourceUID::ID get_uid() const { return uid; }
	[[nodiscard]] Ref<Resource> get_resource() const { return resource; }

	// Loads every internal resource. The last one is the main resource.
	Error load();

	// Adds one line per external resource: "uid::type::path", or "path::type"
	// when it has no UID.
	void list_dependencies(List<String> *out_dependencies, bool in_with_types) const;
	// Adds the class of every internal resource that this engine knows.
	void list_classes(HashSet<StringName> *out_classes) const;

private:
	enum class UidPaths {
		FOLLOW_UID,
		KEEP_SAVED_PATH,
	};

	struct ExternalEntry {
		String path;
		String type;
		ResourceUID::ID uid = ResourceUID::INVALID_ID;
		Ref<ResourceLoader::LoadToken> load_token;
	};

	struct InternalEntry {
		String path;
		uint64_t offset = 0;
	};

	// A resource that is being filled with the properties from the file.
	struct PropertyTarget {
		Ref<Resource> resource;
		Ref<MissingResource> missing_class;
		Dictionary missing_properties;
	};

	struct ResourceChoice {
		Ref<Resource> resource;
		Ref<MissingResource> missing_class;
		// False when the resource is an existing one that already has its path and id.
		bool assign_identity = true;
	};

	// Smallest number of bytes one entry of each kind occupies in a file. A
	// count that needs more room than the file has left is corrupt.
	static constexpr uint64_t MIN_TABLE_STRING_SIZE = 4;
	static constexpr uint64_t MIN_EXTERNAL_ENTRY_SIZE = 8;
	static constexpr uint64_t MIN_EXTERNAL_ENTRY_WITH_UID_SIZE = 16;
	static constexpr uint64_t MIN_INTERNAL_ENTRY_SIZE = 12;
	static constexpr uint64_t MIN_VALUE_SIZE = 4;
	static constexpr uint64_t MIN_DICTIONARY_PAIR_SIZE = 8;
	// The top bit of an array or dictionary count is a leftover flag, always ignored.
	static constexpr uint32_t CONTAINER_COUNT_MASK = 0x7FFFFFFF;

	// Opening.
	[[nodiscard]] bool begin(const Ref<FileAccess> &in_file);
	void read_header_fields();
	void read_tables(UidPaths in_uid_paths);
	void read_string_table();
	void read_external_table(UidPaths in_uid_paths);
	void read_internal_table();
	void prefer_uid_path(int in_index, ExternalEntry &io_entry) const;
	void fail_premature_end();
	[[nodiscard]] bool fits_in_file(uint64_t in_count, uint64_t in_entry_size) const;

	// Primitive reads.
	String read_string();
	StringName read_name();

	// Loading.
	Error start_external_loads();
	[[nodiscard]] String resolve_external_path(const String &in_stored_path) const;
	Error load_internal_resource(int in_index, bool in_is_main);
	[[nodiscard]] bool reuse_cached_internal(const String &in_path);
	Error choose_resource(const String &in_type, bool in_is_main, const String &in_path, ResourceChoice &out_choice);
	[[nodiscard]] bool reuse_replaced(const String &in_type, const String &in_path, ResourceChoice &out_choice);
	Error instantiate_resource(const String &in_type, ResourceChoice &out_choice);
	void assign_identity(Resource &io_resource, const String &in_path, const String &in_scene_id) const;
	Error read_properties(PropertyTarget &io_target);
	void apply_property(PropertyTarget &io_target, const StringName &in_name, Variant &io_value) const;
	void match_declared_type(const Resource &in_resource, const StringName &in_name, Variant &io_value) const;
	void finish_resource(PropertyTarget &io_target, int in_index);

	// Values.
	Error read_value(Variant &out_value);
	Error read_object_reference(Variant &out_value);
	Error read_internal_reference(Variant &out_value);
	void read_external_path_reference(Variant &out_value);
	Error read_external_index_reference(Variant &out_value);
	EntityPath read_entity_path();
	Error read_dictionary(Variant &out_value);
	Error read_array(Variant &out_value);
	Error read_packed_bytes(Variant &out_value);
	Error read_packed_strings(Variant &out_value);
	template <typename T>
	Error read_packed_plain(Variant &out_value);
	template <typename T>
	Error read_packed_reals(Variant &out_value);

	BinaryLoadOptions options;
	// Path of the file being read, used to name its internal resources and in messages.
	String resource_path;
	Ref<FileAccess> file;
	Error status = OK;

	String resource_type;
	uint32_t format_version = 0;
	bool uses_named_scene_ids = false;
	bool uses_uids = false;
	ResourceUID::ID uid = ResourceUID::INVALID_ID;

	Vector<char> scratch;
	Vector<StringName> string_map;
	Vector<ExternalEntry> external_resources;
	Vector<InternalEntry> internal_resources;
	HashMap<String, Ref<Resource>> internal_index_cache;
	// Keeps every loaded resource alive until the reader goes away.
	Vector<Ref<Resource>> loaded_resources;
	Ref<Resource> resource;
};

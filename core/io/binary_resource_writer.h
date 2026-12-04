/**************************************************************************/
/*  binary_resource_writer.h                                              */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/hash_set.h"
#include "core/containers/vector.h"
#include "core/io/binary_resource_wire.h"
#include "core/io/file_access.h"
#include "core/io/resource.h"
#include "core/string/entity_path.h"

// Writes one resource, and every built-in resource it holds, to a binary file.
// Make one writer for each file: the tables it fills while saving are not reset.
class BinaryResourceWriter {
public:
	[[nodiscard]] Error save(const String &in_path, const Ref<Resource> &in_resource, uint32_t in_flags);

private:
	struct PropertyRecord {
		int name_index = 0;
		Variant value;
	};

	// The type and the stored properties of one internal resource.
	struct ResourceRecord {
		String type;
		Vector<PropertyRecord> properties;
	};

	[[nodiscard]] static String class_name_of(const Ref<Resource> &in_resource);
	[[nodiscard]] static String script_class_of(const Ref<Resource> &in_resource);
	[[nodiscard]] static bool is_skipped(const Ref<Resource> &in_resource);

	// Setting up.
	[[nodiscard]] Error open_output(const String &in_path, bool in_compress);
	void read_flags(const String &in_path, uint32_t in_flags);
	[[nodiscard]] bool has_stream_error() const;

	// Finding what to store. Runs before anything is written, because the
	// string table and the external table come ahead of the resource bodies.
	void find_main_resource(const Ref<Resource> &in_resource);
	void find_resources(const Variant &in_value);
	void register_external(const Ref<Resource> &in_resource);
	void collect_resource(const Ref<Resource> &in_resource);
	void collect_property(const Ref<Resource> &in_owner, const PropertyInfo &in_info);
	void collect_entity_path_names(const EntityPath &in_path);
	int intern_name(const StringName &in_name);

	// Describing each resource.
	void collect_records();
	void add_record(const Ref<Resource> &in_resource);
	[[nodiscard]] bool is_stored_property(const PropertyInfo &in_info, const Dictionary &in_missing) const;
	[[nodiscard]] Variant stored_value(const Ref<Resource> &in_resource, const PropertyInfo &in_info, const Dictionary &in_missing) const;
	[[nodiscard]] static bool equals_default(const Ref<Resource> &in_resource, const StringName &in_name, const Variant &in_value);

	// Writing the file, in order.
	void write_magic() const;
	void write_header(const Ref<Resource> &in_resource, const String &in_path) const;
	void write_string_table() const;
	void write_external_table() const;
	void write_internal_table(const String &in_path);
	void write_bodies();
	void patch_body_offsets() const;
	void drop_duplicate_scene_ids();
	void ensure_scene_id(const Ref<Resource> &in_resource);

	// Values.
	void write_variant(const Variant &in_value) const;
	void write_int(const Variant &in_value) const;
	void write_float(const Variant &in_value) const;
	void write_text(uint32_t in_tag, const Variant &in_value) const;
	void write_entity_path(const Variant &in_value) const;
	void write_path_part(const StringName &in_part) const;
	void write_object(const Variant &in_value) const;
	void write_dictionary(const Variant &in_value) const;
	void write_array(const Variant &in_value) const;
	void write_packed_bytes(const Variant &in_value) const;
	template <typename T>
	void write_real_value(uint32_t in_tag, const Variant &in_value) const;
	template <typename T>
	void write_int_value(uint32_t in_tag, const Variant &in_value) const;
	template <typename T>
	void write_packed(uint32_t in_tag, const Variant &in_value) const;
	void write_element(int32_t in_element) const;
	void write_element(int64_t in_element) const;
	void write_element(float in_element) const;
	void write_element(double in_element) const;
	void write_element(const String &in_element) const;
	void write_element(const Vector2 &in_element) const;
	void write_element(const Vector3 &in_element) const;
	void write_element(const Vector4 &in_element) const;
	void write_element(const Color &in_element) const;

	Ref<FileAccess> file;
	bool compressed = false;
	bool big_endian = false;
	bool relative_paths = false;
	bool skip_editor_properties = false;
	bool bundle_resources = false;
	bool takeover_paths = false;
	// Directory of the file, and its path inside the project.
	String base_dir;
	String project_path;

	Vector<StringName> strings;
	HashMap<StringName, int> string_ids;

	Vector<Ref<Resource>> external_order;
	HashMap<Ref<Resource>, int> external_index;

	HashSet<Ref<Resource>> visited;
	Vector<Ref<Resource>> saved_resources;
	// Values of properties that are generated while saving, kept as they were found.
	HashMap<Ref<Resource>, HashMap<StringName, Variant>> generated_values;
	Vector<ResourceRecord> records;

	HashSet<String> used_scene_ids;
	HashMap<Ref<Resource>, int> resource_ids;
	// Where each body offset goes in the internal table, and where each body starts.
	Vector<uint64_t> offset_slots;
	Vector<uint64_t> body_offsets;
};

/**************************************************************************/
/*  binary_resource_writer.cpp                                            */

#include "core/io/binary_resource_writer.h"

#include "core/config/project_settings.h"
#include "core/error/error_macros.h"
#include "core/io/file_access_compressed.h"
#include "core/io/missing_resource.h"
#include "core/io/resource_saver.h"
#include "core/object/script_language.h"
#include "core/version.h"
#include "scene/property_utils.h"

#include <utility>

namespace Wire = BinaryResourceWire;

String BinaryResourceWriter::class_name_of(const Ref<Resource> &in_resource) {
	const Ref<MissingResource> missing = in_resource;
	return missing.is_valid() ? missing->get_original_class() : in_resource->get_class();
}

String BinaryResourceWriter::script_class_of(const Ref<Resource> &in_resource) {
	// Prefabs are saved without a script class.
	if (in_resource->is_class("Prefab")) {
		return String();
	}
	const Ref<Script> script = in_resource->get_script();
	return script.is_valid() ? String(script->get_global_name()) : String();
}

bool BinaryResourceWriter::is_skipped(const Ref<Resource> &in_resource) {
	return in_resource.is_null() || in_resource->get_meta(CACHED_NAME("_skip_save_"), false);
}

Error BinaryResourceWriter::open_output(const String &in_path, bool in_compress) {
	compressed = in_compress;
	Error err = OK;
	if (in_compress) {
		Ref<FileAccessCompressed> compressed_file;
		compressed_file.instantiate();
		compressed_file->configure("RSCC");
		file = compressed_file;
		err = compressed_file->open_internal(in_path, FileAccess::WRITE);
	} else {
		file = FileAccess::open(in_path, FileAccess::WRITE, &err);
	}
	return err;
}

void BinaryResourceWriter::read_flags(const String &in_path, uint32_t in_flags) {
	big_endian = (in_flags & ResourceSaver::FLAG_SAVE_BIG_ENDIAN) != 0;
	relative_paths = (in_flags & ResourceSaver::FLAG_RELATIVE_PATHS) != 0;
	skip_editor_properties = (in_flags & ResourceSaver::FLAG_OMIT_EDITOR_PROPERTIES) != 0;
	bundle_resources = (in_flags & ResourceSaver::FLAG_BUNDLE_RESOURCES) != 0;
	// A path of the form "res://file::id" only makes sense for a file inside the project.
	takeover_paths = (in_flags & ResourceSaver::FLAG_REPLACE_SUBRESOURCE_PATHS) != 0 && in_path.begins_with("res://");
	base_dir = in_path.get_base_dir();
	project_path = ProjectSettings::get_singleton()->localize_path(in_path);
}

bool BinaryResourceWriter::has_stream_error() const {
	return file->get_error() != OK && file->get_error() != ERR_FILE_EOF;
}

Error BinaryResourceWriter::save(const String &in_path, const Ref<Resource> &in_resource, uint32_t in_flags) {
	Resource::seed_scene_unique_id(in_path.hash());

	const Error open_error = open_output(in_path, (in_flags & ResourceSaver::FLAG_COMPRESS) != 0);
	RETURN_VALUE_IF_MSG(open_error != OK, open_error, vformat("Cannot create file '%s'.", in_path));
	read_flags(in_path, in_flags);

	find_main_resource(in_resource);

	// A compressed stream already wrote its own magic.
	if (!compressed) {
		write_magic();
	}
	Wire::Preamble preamble;
	preamble.big_endian = big_endian;
	// The header flags say whether reals are doubles, so this word stays zero.
	preamble.real64 = false;
	preamble.engine_major = ORBLIT_VERSION_MAJOR;
	preamble.engine_minor = ORBLIT_VERSION_MINOR;
	preamble.format = Wire::FORMAT_VERSION;
	Wire::write_preamble(file, preamble);
	RETURN_VALUE_IF(has_stream_error(), ERR_CANT_CREATE);

	write_header(in_resource, in_path);
	collect_records();
	write_string_table();
	write_external_table();
	write_internal_table(in_path);
	write_bodies();
	patch_body_offsets();

	file->seek_end();
	write_magic();
	return has_stream_error() ? ERR_CANT_CREATE : OK;
}

void BinaryResourceWriter::find_main_resource(const Ref<Resource> &in_resource) {
	if (!is_skipped(in_resource)) {
		collect_resource(in_resource);
	}
}

void BinaryResourceWriter::find_resources(const Variant &in_value) {
	switch (in_value.get_type()) {
		case Variant::OBJECT: {
			const Ref<Resource> resource = in_value;
			if (is_skipped(resource)) {
				return;
			}
			if (!bundle_resources && !resource->is_built_in()) {
				register_external(resource);
				return;
			}
			collect_resource(resource);
		} break;
		case Variant::ARRAY: {
			const Array array = in_value;
			find_resources(array.get_typed_script());
			for (const Variant &element : array) {
				find_resources(element);
			}
		} break;
		case Variant::DICTIONARY: {
			const Dictionary dictionary = in_value;
			find_resources(dictionary.get_typed_key_script());
			find_resources(dictionary.get_typed_value_script());
			for (const KeyValue<Variant, Variant> &pair : dictionary) {
				find_resources(pair.key);
				find_resources(pair.value);
			}
		} break;
		case Variant::ENTITY_PATH:
			collect_entity_path_names(in_value);
			break;
		default:
			break;
	}
}

void BinaryResourceWriter::register_external(const Ref<Resource> &in_resource) {
	if (external_index.has(in_resource)) {
		return;
	}
	if (in_resource->get_path() == project_path) {
		PRINT_ERROR(vformat("Circular reference to resource being saved found: '%s' will be null next time it's loaded.", base_dir));
		return;
	}
	external_index[in_resource] = external_order.size();
	external_order.push_back(in_resource);
}

void BinaryResourceWriter::collect_resource(const Ref<Resource> &in_resource) {
	if (visited.has(in_resource)) {
		return;
	}
	visited.insert(in_resource);

	List<PropertyInfo> properties;
	in_resource->get_property_list(&properties);
	for (const PropertyInfo &info : properties) {
		if (info.usage & PROPERTY_USAGE_STORAGE) {
			collect_property(in_resource, info);
		}
	}
	// A resource comes after everything it refers to, so each body can name its parts.
	saved_resources.push_back(in_resource);
}

void BinaryResourceWriter::collect_property(const Ref<Resource> &in_owner, const PropertyInfo &in_info) {
	const Variant value = in_owner->get(in_info.name);
	if (!(in_info.usage & PROPERTY_USAGE_RESOURCE_NOT_PERSISTENT)) {
		find_resources(value);
		return;
	}
	generated_values[in_owner][in_info.name] = value;
	// A generated resource is stored inline and never looked through for further parts.
	const Ref<Resource> generated = value;
	if (generated.is_null()) {
		find_resources(value);
		return;
	}
	visited.insert(generated);
	saved_resources.push_back(generated);
}

void BinaryResourceWriter::collect_entity_path_names(const EntityPath &in_path) {
	for (int i = 0; i < in_path.get_name_count(); i++) {
		intern_name(in_path.get_name(i));
	}
	for (int i = 0; i < in_path.get_subname_count(); i++) {
		intern_name(in_path.get_subname(i));
	}
}

// Interning adds a new name and answers its index in one step, so a name never gets two indexes.
int BinaryResourceWriter::intern_name(const StringName &in_name) {
	const int *known = string_ids.getptr(in_name);
	if (known != nullptr) {
		return *known;
	}
	const int index = strings.size();
	string_ids[in_name] = index;
	strings.push_back(in_name);
	return index;
}

void BinaryResourceWriter::collect_records() {
	for (const Ref<Resource> &resource : saved_resources) {
		add_record(resource);
	}
}

void BinaryResourceWriter::add_record(const Ref<Resource> &in_resource) {
	const Dictionary missing_properties = in_resource->get_meta(META_MISSING_RESOURCES, Dictionary());

	ResourceRecord record;
	record.type = class_name_of(in_resource);

	List<PropertyInfo> properties;
	in_resource->get_property_list(&properties);
	for (const PropertyInfo &info : properties) {
		if (!is_stored_property(info, missing_properties)) {
			continue;
		}
		PropertyRecord property;
		// The name is added even when the value turns out to be a default and is
		// left out, which keeps the string table the same as in earlier releases.
		property.name_index = intern_name(info.name);
		property.value = stored_value(in_resource, info, missing_properties);
		if (equals_default(in_resource, info.name, property.value)) {
			continue;
		}
		record.properties.push_back(std::move(property));
	}
	records.push_back(std::move(record));
}

bool BinaryResourceWriter::is_stored_property(const PropertyInfo &in_info, const Dictionary &in_missing) const {
	if (skip_editor_properties && in_info.name.begins_with("__editor")) {
		return false;
	}
	if (in_info.name == META_PROPERTY_MISSING_RESOURCES) {
		return false;
	}
	return (in_info.usage & PROPERTY_USAGE_STORAGE) || in_missing.has(in_info.name);
}

Variant BinaryResourceWriter::stored_value(const Ref<Resource> &in_resource, const PropertyInfo &in_info, const Dictionary &in_missing) const {
	Variant value;
	if (!(in_info.usage & PROPERTY_USAGE_RESOURCE_NOT_PERSISTENT)) {
		value = in_resource->get(in_info.name);
	} else if (const HashMap<StringName, Variant> *generated = generated_values.getptr(in_resource)) {
		if (const Variant *found = generated->getptr(in_info.name)) {
			value = *found;
		}
	}
	// A resource that failed to load is kept in the metadata. It is written
	// back unless the property has been given a new resource since.
	if (in_info.type == Variant::OBJECT && in_missing.has(in_info.name)) {
		const Ref<Resource> replacement = value;
		if (replacement.is_null()) {
			value = in_missing[in_info.name];
		}
	}
	return value;
}

bool BinaryResourceWriter::equals_default(const Ref<Resource> &in_resource, const StringName &in_name, const Variant &in_value) {
	// A script is always stored, because its default depends on the script itself.
	if (in_name == CoreStringName(script)) {
		return false;
	}
	const Variant default_value = PropertyUtils::get_property_default_value(in_resource.ptr(), in_name);
	return default_value.get_type() != Variant::NIL && bool(Variant::evaluate(Variant::OP_EQUAL, in_value, default_value));
}

void BinaryResourceWriter::write_magic() const {
	file->store_buffer(reinterpret_cast<const uint8_t *>("RSRC"), 4);
}

void BinaryResourceWriter::write_header(const Ref<Resource> &in_resource, const String &in_path) const {
	Wire::write_counted_string(file, class_name_of(in_resource));
	// Offset of the import metadata block. This writer stores none.
	file->store_64(0);

	const String script_class = script_class_of(in_resource);
	uint32_t flags = Wire::FLAG_NAMED_SCENE_IDS | Wire::FLAG_UIDS;
#ifdef REAL_T_IS_DOUBLE
	flags |= Wire::FLAG_REAL_IS_DOUBLE;
#endif
	if (!script_class.is_empty()) {
		flags |= Wire::FLAG_HAS_SCRIPT_CLASS;
	}
	file->store_32(flags);
	file->store_64(uint64_t(ResourceSaver::get_resource_id_for_path(in_path, true)));
	if (!script_class.is_empty()) {
		Wire::write_counted_string(file, script_class);
	}
	for (int i = 0; i < Wire::RESERVED_HEADER_WORDS; i++) {
		file->store_32(0);
	}
}

void BinaryResourceWriter::write_string_table() const {
	file->store_32(uint32_t(strings.size()));
	for (const StringName &name : strings) {
		Wire::write_counted_string(file, name);
	}
}

void BinaryResourceWriter::write_external_table() const {
	file->store_32(uint32_t(external_order.size()));
	for (const Ref<Resource> &resource : external_order) {
		const String resource_path = resource->get_path();
		Wire::write_counted_string(file, resource->get_save_class());
		Wire::write_counted_string(file, relative_paths ? base_dir.path_to_file(resource_path) : resource_path);
		file->store_64(uint64_t(ResourceSaver::get_resource_id_for_path(resource_path, false)));
	}
}

void BinaryResourceWriter::drop_duplicate_scene_ids() {
	for (const Ref<Resource> &resource : saved_resources) {
		const String id = resource->get_scene_unique_id();
		if (!resource->is_built_in() || id.is_empty()) {
			continue;
		}
		if (used_scene_ids.has(id)) {
			resource->set_scene_unique_id("");
		} else {
			used_scene_ids.insert(id);
		}
	}
}

void BinaryResourceWriter::ensure_scene_id(const Ref<Resource> &in_resource) {
	if (!in_resource->get_scene_unique_id().is_empty()) {
		return;
	}
	String id;
	do {
		id = class_name_of(in_resource) + "_" + Resource::generate_scene_unique_id();
	} while (used_scene_ids.has(id));
	in_resource->set_scene_unique_id(id);
	used_scene_ids.insert(id);
}

void BinaryResourceWriter::write_internal_table(const String &in_path) {
	file->store_32(uint32_t(saved_resources.size()));
	drop_duplicate_scene_ids();

	int index = 0;
	for (const Ref<Resource> &resource : saved_resources) {
		if (resource->is_built_in()) {
			ensure_scene_id(resource);
			Wire::write_counted_string(file, "local://" + resource->get_scene_unique_id());
			if (takeover_paths) {
				resource->set_path(in_path + "::" + resource->get_scene_unique_id(), true);
			}
#ifdef TOOLS_ENABLED
			resource->set_edited(false);
#endif
		} else {
			Wire::write_counted_string(file, resource->get_path());
		}
		// The body offset is not known yet. A zero is written here and patched later.
		offset_slots.push_back(file->get_position());
		file->store_64(0);
		resource_ids[resource] = index++;
	}
}

void BinaryResourceWriter::write_bodies() {
	for (const ResourceRecord &record : records) {
		body_offsets.push_back(file->get_position());
		Wire::write_counted_string(file, record.type);
		file->store_32(uint32_t(record.properties.size()));
		for (const PropertyRecord &property : record.properties) {
			file->store_32(uint32_t(property.name_index));
			write_variant(property.value);
		}
	}
}

void BinaryResourceWriter::patch_body_offsets() const {
	for (int i = 0; i < body_offsets.size(); i++) {
		file->seek(offset_slots[i]);
		file->store_64(body_offsets[i]);
	}
}

template <typename T>
void BinaryResourceWriter::write_real_value(uint32_t in_tag, const Variant &in_value) const {
	const T value = in_value;
	file->store_32(in_tag);
	Wire::write_real_record(file, value);
}

template <typename T>
void BinaryResourceWriter::write_int_value(uint32_t in_tag, const Variant &in_value) const {
	const T value = in_value;
	file->store_32(in_tag);
	Wire::write_int_record(file, value);
}

void BinaryResourceWriter::write_element(int32_t in_element) const {
	file->store_32(uint32_t(in_element));
}

void BinaryResourceWriter::write_element(int64_t in_element) const {
	file->store_64(uint64_t(in_element));
}

void BinaryResourceWriter::write_element(float in_element) const {
	file->store_float(in_element);
}

void BinaryResourceWriter::write_element(double in_element) const {
	file->store_double(in_element);
}

void BinaryResourceWriter::write_element(const String &in_element) const {
	Wire::write_counted_string(file, in_element);
}

void BinaryResourceWriter::write_element(const Vector2 &in_element) const {
	Wire::write_real_record(file, in_element);
}

void BinaryResourceWriter::write_element(const Vector3 &in_element) const {
	Wire::write_real_record(file, in_element);
}

void BinaryResourceWriter::write_element(const Vector4 &in_element) const {
	Wire::write_real_record(file, in_element);
}

void BinaryResourceWriter::write_element(const Color &in_element) const {
	Wire::write_color(file, in_element);
}

template <typename T>
void BinaryResourceWriter::write_packed(uint32_t in_tag, const Variant &in_value) const {
	const Vector<T> elements = in_value;
	file->store_32(in_tag);
	file->store_32(uint32_t(elements.size()));
	for (const T &element : elements) {
		write_element(element);
	}
}

void BinaryResourceWriter::write_packed_bytes(const Variant &in_value) const {
	const Vector<uint8_t> bytes = in_value;
	file->store_32(Wire::TAG_PACKED_BYTES);
	file->store_32(uint32_t(bytes.size()));
	file->store_buffer(bytes.ptr(), bytes.size());
	Wire::write_padding(file, uint32_t(bytes.size()));
}

void BinaryResourceWriter::write_int(const Variant &in_value) const {
	const int64_t number = in_value;
	if (number > INT32_MAX || number < INT32_MIN) {
		file->store_32(Wire::TAG_INT64);
		file->store_64(uint64_t(number));
	} else {
		file->store_32(Wire::TAG_INT);
		file->store_32(uint32_t(number));
	}
}

void BinaryResourceWriter::write_float(const Variant &in_value) const {
	const double number = in_value;
	const float narrowed = float(number);
	// A float that survives the round trip through single precision is stored
	// short. NaN never compares equal, so it is stored as a double.
	if (double(narrowed) == number) {
		file->store_32(Wire::TAG_FLOAT);
		file->store_real(narrowed);
	} else {
		file->store_32(Wire::TAG_DOUBLE);
		file->store_double(number);
	}
}

void BinaryResourceWriter::write_text(uint32_t in_tag, const Variant &in_value) const {
	const String text = in_value;
	file->store_32(in_tag);
	Wire::write_counted_string(file, text);
}

void BinaryResourceWriter::write_path_part(const StringName &in_part) const {
	const int *index = string_ids.getptr(in_part);
	if (index != nullptr) {
		file->store_32(uint32_t(*index));
	} else {
		Wire::write_inline_name(file, in_part);
	}
}

void BinaryResourceWriter::write_entity_path(const Variant &in_value) const {
	const EntityPath path = in_value;
	file->store_32(Wire::TAG_ENTITY_PATH);
	file->store_16(path.get_name_count());
	uint16_t subname_word = path.get_subname_count();
	if (path.is_absolute()) {
		subname_word |= Wire::ABSOLUTE_PATH_BIT;
	}
	file->store_16(subname_word);
	for (int i = 0; i < path.get_name_count(); i++) {
		write_path_part(path.get_name(i));
	}
	for (int i = 0; i < path.get_subname_count(); i++) {
		write_path_part(path.get_subname(i));
	}
}

void BinaryResourceWriter::write_object(const Variant &in_value) const {
	file->store_32(Wire::TAG_OBJECT);
	const Ref<Resource> resource = in_value;
	if (is_skipped(resource)) {
		file->store_32(Wire::REF_NONE);
		return;
	}
	if (!resource->is_built_in()) {
		// A bundled resource has no external entry and is written as entry 0, as earlier releases did.
		const int *external = external_index.getptr(resource);
		file->store_32(Wire::REF_EXTERNAL_INDEX);
		file->store_32(uint32_t(external != nullptr ? *external : 0));
		return;
	}
	const int *internal = resource_ids.getptr(resource);
	if (internal == nullptr) {
		file->store_32(Wire::REF_NONE);
		RETURN_AFTER_ERROR_MSG("Resource was not pre cached for the resource section, most likely due to circular reference.");
	}
	file->store_32(Wire::REF_INTERNAL);
	file->store_32(uint32_t(*internal));
}

void BinaryResourceWriter::write_dictionary(const Variant &in_value) const {
	const Dictionary dictionary = in_value;
	file->store_32(Wire::TAG_DICTIONARY);
	file->store_32(uint32_t(dictionary.size()));
	for (const KeyValue<Variant, Variant> &pair : dictionary) {
		write_variant(pair.key);
		write_variant(pair.value);
	}
}

void BinaryResourceWriter::write_array(const Variant &in_value) const {
	const Array array = in_value;
	file->store_32(Wire::TAG_ARRAY);
	file->store_32(uint32_t(array.size()));
	for (const Variant &element : array) {
		write_variant(element);
	}
}

void BinaryResourceWriter::write_variant(const Variant &in_value) const {
	switch (in_value.get_type()) {
		case Variant::NIL:
			file->store_32(Wire::TAG_NIL);
			break;
		case Variant::BOOL:
			file->store_32(Wire::TAG_BOOL);
			file->store_32(bool(in_value) ? 1 : 0);
			break;
		case Variant::INT:
			write_int(in_value);
			break;
		case Variant::FLOAT:
			write_float(in_value);
			break;
		case Variant::STRING:
			write_text(Wire::TAG_STRING, in_value);
			break;
		case Variant::STRING_NAME:
			write_text(Wire::TAG_STRING_NAME, in_value);
			break;
		case Variant::VECTOR2:
			write_real_value<Vector2>(Wire::TAG_VECTOR2, in_value);
			break;
		case Variant::RECT2:
			write_real_value<Rect2>(Wire::TAG_RECT2, in_value);
			break;
		case Variant::VECTOR3:
			write_real_value<Vector3>(Wire::TAG_VECTOR3, in_value);
			break;
		case Variant::VECTOR4:
			write_real_value<Vector4>(Wire::TAG_VECTOR4, in_value);
			break;
		case Variant::PLANE:
			write_real_value<Plane>(Wire::TAG_PLANE, in_value);
			break;
		case Variant::QUATERNION:
			write_real_value<Quaternion>(Wire::TAG_QUATERNION, in_value);
			break;
		case Variant::AABB:
			write_real_value<AABB>(Wire::TAG_AABB, in_value);
			break;
		case Variant::TRANSFORM2D:
			write_real_value<Transform2D>(Wire::TAG_TRANSFORM2D, in_value);
			break;
		case Variant::BASIS:
			write_real_value<Basis>(Wire::TAG_BASIS, in_value);
			break;
		case Variant::TRANSFORM3D:
			write_real_value<Transform3D>(Wire::TAG_TRANSFORM3D, in_value);
			break;
		case Variant::PROJECTION:
			write_real_value<Projection>(Wire::TAG_PROJECTION, in_value);
			break;
		case Variant::VECTOR2I:
			write_int_value<Vector2i>(Wire::TAG_VECTOR2I, in_value);
			break;
		case Variant::RECT2I:
			write_int_value<Rect2i>(Wire::TAG_RECT2I, in_value);
			break;
		case Variant::VECTOR3I:
			write_int_value<Vector3i>(Wire::TAG_VECTOR3I, in_value);
			break;
		case Variant::VECTOR4I:
			write_int_value<Vector4i>(Wire::TAG_VECTOR4I, in_value);
			break;
		case Variant::COLOR: {
			const Color color = in_value;
			file->store_32(Wire::TAG_COLOR);
			Wire::write_color(file, color);
		} break;
		case Variant::ENTITY_PATH:
			write_entity_path(in_value);
			break;
		case Variant::RID: {
			const RID rid = in_value;
			file->store_32(Wire::TAG_RID);
			PRINT_WARNING("Can't save RIDs.");
			file->store_32(uint32_t(rid.get_id()));
		} break;
		case Variant::OBJECT:
			write_object(in_value);
			break;
		case Variant::CALLABLE:
			file->store_32(Wire::TAG_CALLABLE);
			PRINT_WARNING("Can't save Callables.");
			break;
		case Variant::SIGNAL:
			file->store_32(Wire::TAG_SIGNAL);
			PRINT_WARNING("Can't save Signals.");
			break;
		case Variant::DICTIONARY:
			write_dictionary(in_value);
			break;
		case Variant::ARRAY:
			write_array(in_value);
			break;
		case Variant::PACKED_BYTE_ARRAY:
			write_packed_bytes(in_value);
			break;
		case Variant::PACKED_INT32_ARRAY:
			write_packed<int32_t>(Wire::TAG_PACKED_INT32S, in_value);
			break;
		case Variant::PACKED_INT64_ARRAY:
			write_packed<int64_t>(Wire::TAG_PACKED_INT64S, in_value);
			break;
		case Variant::PACKED_FLOAT32_ARRAY:
			write_packed<float>(Wire::TAG_PACKED_FLOAT32S, in_value);
			break;
		case Variant::PACKED_FLOAT64_ARRAY:
			write_packed<double>(Wire::TAG_PACKED_FLOAT64S, in_value);
			break;
		case Variant::PACKED_STRING_ARRAY:
			write_packed<String>(Wire::TAG_PACKED_STRINGS, in_value);
			break;
		case Variant::PACKED_VECTOR2_ARRAY:
			write_packed<Vector2>(Wire::TAG_PACKED_VECTOR2S, in_value);
			break;
		case Variant::PACKED_VECTOR3_ARRAY:
			write_packed<Vector3>(Wire::TAG_PACKED_VECTOR3S, in_value);
			break;
		case Variant::PACKED_COLOR_ARRAY:
			write_packed<Color>(Wire::TAG_PACKED_COLORS, in_value);
			break;
		case Variant::PACKED_VECTOR4_ARRAY:
			write_packed<Vector4>(Wire::TAG_PACKED_VECTOR4S, in_value);
			break;
		default:
			RETURN_AFTER_ERROR_MSG("Invalid variant.");
	}
}

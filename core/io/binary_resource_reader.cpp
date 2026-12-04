/**************************************************************************/
/*  binary_resource_reader.cpp                                            */

#include "core/io/binary_resource_reader.h"

#include "core/config/project_settings.h"
#include "core/io/binary_resource_wire.h"
#include "core/object/class_registry.h"

namespace Wire = BinaryResourceWire;

BinaryResourceReader::BinaryResourceReader(const String &in_path, BinaryLoadOptions in_options) :
		options(std::move(in_options)),
		resource_path(ProjectSettings::get_singleton()->localize_path(in_path)) {
}

bool BinaryResourceReader::fits_in_file(uint64_t in_count, uint64_t in_entry_size) const {
	return in_count * in_entry_size <= Wire::bytes_left(file);
}

String BinaryResourceReader::read_string() {
	return Wire::read_counted_string(file, scratch);
}

StringName BinaryResourceReader::read_name() {
	const uint32_t id = file->get_32();
	if (id & Wire::INLINE_NAME_BIT) {
		const uint32_t length = id & ~Wire::INLINE_NAME_BIT;
		RETURN_VALUE_IF_MSG(length > Wire::bytes_left(file), StringName(), "Invalid name length, corrupt binary resource.");
		if (length == 0) {
			return StringName();
		}
		if (int(length) > scratch.size()) {
			scratch.resize(length);
		}
		file->get_buffer(reinterpret_cast<uint8_t *>(scratch.ptrw()), length);
		return String::utf8(scratch.ptr(), length);
	}
	RETURN_VALUE_IF_BAD_INDEX(int64_t(id), string_map.size(), StringName());
	return string_map[id];
}

void BinaryResourceReader::open_header(const Ref<FileAccess> &in_file) {
	if (begin(in_file)) {
		read_header_fields();
	}
}

void BinaryResourceReader::open_for_load(const Ref<FileAccess> &in_file) {
	if (begin(in_file)) {
		read_header_fields();
		read_tables(UidPaths::FOLLOW_UID);
	}
}

void BinaryResourceReader::open_for_listing(const Ref<FileAccess> &in_file) {
	if (begin(in_file)) {
		read_header_fields();
		read_tables(UidPaths::KEEP_SAVED_PATH);
	}
}

bool BinaryResourceReader::begin(const Ref<FileAccess> &in_file) {
	status = OK;
	file = in_file;
	bool compressed = false;
	const Error err = Wire::open_stream(file, compressed);
	if (err == ERR_FILE_UNRECOGNIZED) {
		status = err;
		file.unref();
		RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Unrecognized binary resource file: '%s'.", resource_path));
	}
	if (err != OK) {
		status = err;
		file.unref();
		RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Failed to open binary resource file: '%s'.", resource_path));
	}

	const Wire::Preamble preamble = Wire::read_preamble(file);
	format_version = preamble.format;
	if (!preamble.is_supported()) {
		// The status stays OK, so load() finds no resources and reports
		// ERR_FILE_EOF. Callers that probe files rely on that result.
		file.unref();
		RETURN_VALUE_AFTER_ERROR_MSG(false, preamble.unsupported_message(resource_path));
	}
	return true;
}

void BinaryResourceReader::read_header_fields() {
	resource_type = read_string();
	file->get_64(); // The import metadata offset is not needed to load.
	const uint32_t flags = file->get_32();
	uses_named_scene_ids = flags & Wire::FLAG_NAMED_SCENE_IDS;
	uses_uids = flags & Wire::FLAG_UIDS;
	file->real_is_double = flags & Wire::FLAG_REAL_IS_DOUBLE;

	const uint64_t saved_uid = file->get_64();
	uid = uses_uids ? ResourceUID::ID(saved_uid) : ResourceUID::INVALID_ID;

	if (flags & Wire::FLAG_HAS_SCRIPT_CLASS) {
		static_cast<void>(read_string()); // The script class is only needed by peek_script_class().
	}
	for (int i = 0; i < Wire::RESERVED_HEADER_WORDS; i++) {
		file->get_32();
	}
}

void BinaryResourceReader::read_tables(UidPaths in_uid_paths) {
	read_string_table();
	if (status == OK) {
		read_external_table(in_uid_paths);
	}
	if (status == OK) {
		read_internal_table();
	}
	// The error code is read because measuring the remaining bytes seeks, and
	// a seek clears the plain end-of-file flag but not the error code.
	if (status == OK && file->get_error() == ERR_FILE_EOF) {
		fail_premature_end();
	}
}

void BinaryResourceReader::fail_premature_end() {
	status = ERR_FILE_CORRUPT;
	file.unref();
	RETURN_AFTER_ERROR_MSG(vformat("Premature end of file (EOF): '%s'.", resource_path));
}

void BinaryResourceReader::read_string_table() {
	const uint32_t count = file->get_32();
	if (!fits_in_file(count, MIN_TABLE_STRING_SIZE)) {
		fail_premature_end();
		return;
	}
	string_map.resize(count);
	for (uint32_t i = 0; i < count; i++) {
		string_map.write[i] = StringName(read_string());
	}
}

void BinaryResourceReader::read_external_table(UidPaths in_uid_paths) {
	const uint32_t count = file->get_32();
	if (!fits_in_file(count, uses_uids ? MIN_EXTERNAL_ENTRY_WITH_UID_SIZE : MIN_EXTERNAL_ENTRY_SIZE)) {
		fail_premature_end();
		return;
	}
	for (uint32_t i = 0; i < count; i++) {
		ExternalEntry entry;
		entry.type = read_string();
		entry.path = read_string();
		if (uses_uids) {
			entry.uid = ResourceUID::ID(file->get_64());
			if (in_uid_paths == UidPaths::FOLLOW_UID) {
				prefer_uid_path(i, entry);
			}
		}
		external_resources.push_back(entry);
	}
}

void BinaryResourceReader::prefer_uid_path(int in_index, ExternalEntry &io_entry) const {
	if (io_entry.uid == ResourceUID::INVALID_ID) {
		return;
	}
	ResourceUID *uids = ResourceUID::get_singleton();
	if (uids->has_id(io_entry.uid)) {
		io_entry.path = uids->get_id_path(io_entry.uid);
		return;
	}
#ifdef TOOLS_ENABLED
	// The UID cache is rebuilt during the first filesystem scan, so a missing UID is expected then.
	if (ResourceLoader::get_resource_uid(resource_path) == io_entry.uid) {
		return;
	}
#endif
	PRINT_WARNING(vformat("'%s': In external resource #%d, invalid UID: '%s' - using text path instead: '%s'.", resource_path, in_index, uids->id_to_text(io_entry.uid), io_entry.path));
}

void BinaryResourceReader::read_internal_table() {
	const uint32_t count = file->get_32();
	if (!fits_in_file(count, MIN_INTERNAL_ENTRY_SIZE)) {
		fail_premature_end();
		return;
	}
	for (uint32_t i = 0; i < count; i++) {
		InternalEntry entry;
		entry.path = read_string();
		entry.offset = file->get_64();
		internal_resources.push_back(entry);
	}
}

void BinaryResourceReader::list_dependencies(List<String> *out_dependencies, bool in_with_types) const {
	for (const ExternalEntry &entry : external_resources) {
		String line;
		String fallback_path;
		if (entry.uid != ResourceUID::INVALID_ID) {
			line = ResourceUID::get_singleton()->id_to_text(entry.uid);
			// The dependency editor falls back to the path when the UID no longer resolves.
			fallback_path = entry.path;
		} else {
			line = entry.path;
		}
		if (in_with_types && !entry.type.is_empty()) {
			line += "::" + entry.type;
		}
		if (!fallback_path.is_empty()) {
			if (!in_with_types) {
				line += "::"; // Keeps the path in third place when there is no type.
			}
			line += "::" + fallback_path;
		}
		out_dependencies->push_back(line);
	}
}

void BinaryResourceReader::list_classes(HashSet<StringName> *out_classes) const {
	for (const InternalEntry &entry : internal_resources) {
		file->seek(entry.offset);
		Vector<char> type_buffer;
		const String type_name = Wire::read_counted_string(file, type_buffer);
		if (!file->get_error() && !type_name.is_empty() && ClassRegistry::class_exists(type_name)) {
			out_classes->insert(type_name);
		}
	}
}

Error BinaryResourceReader::load() {
	if (status != OK) {
		return status;
	}
	const Error external_err = start_external_loads();
	if (external_err != OK) {
		return external_err;
	}
	if (internal_resources.is_empty()) {
		return ERR_FILE_EOF;
	}
	const int main_index = internal_resources.size() - 1;
	for (int i = 0; i <= main_index; i++) {
		const Error err = load_internal_resource(i, i == main_index);
		if (err != OK) {
			return err;
		}
	}
	return OK;
}

String BinaryResourceReader::resolve_external_path(const String &in_stored_path) const {
	String path = in_stored_path;
	if (options.remaps.has(path)) {
		path = options.remaps[path];
	}
	if (!path.contains("://") && path.is_relative_path()) {
		// The directory comes from the remapped path and the file name from the
		// stored one, as in every released version.
		path = ProjectSettings::get_singleton()->localize_path(path.get_base_dir().path_join(in_stored_path));
	}
	return path;
}

Error BinaryResourceReader::start_external_loads() {
	const ResourceLoader::LoadThreadMode thread_mode = options.use_sub_threads ? ResourceLoader::LOAD_THREAD_DISTRIBUTE : ResourceLoader::LOAD_THREAD_FROM_CURRENT;
	for (ExternalEntry &entry : external_resources) {
		// The remap is applied here and not when the table is read, so that
		// listing dependencies still reports what the file stores.
		entry.path = resolve_external_path(entry.path);
		entry.load_token = ResourceLoader::_load_start(entry.path, entry.type, thread_mode, options.external_cache_mode);
		if (entry.load_token.is_valid()) {
			continue;
		}
		if (!ResourceLoader::get_abort_on_missing_resources()) {
			ResourceLoader::notify_dependency_error(resource_path, entry.path, entry.type);
			continue;
		}
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_MISSING_DEPENDENCIES, vformat("Can't load dependency: '%s'.", entry.path));
	}
	return OK;
}

bool BinaryResourceReader::reuse_cached_internal(const String &in_path) {
	if (options.cache_mode != ResourceFormatLoader::CACHE_MODE_REUSE || !ResourceCache::has(in_path)) {
		return false;
	}
	const Ref<Resource> cached = ResourceCache::get_ref(in_path);
	if (cached.is_null()) {
		return false;
	}
	internal_index_cache[in_path] = cached;
	return true;
}

Error BinaryResourceReader::load_internal_resource(int in_index, bool in_is_main) {
	InternalEntry &entry = internal_resources.write[in_index];
	String path;
	String scene_id;
	if (in_is_main) {
		if (options.cache_mode != ResourceFormatLoader::CACHE_MODE_IGNORE && !ResourceCache::has(resource_path)) {
			path = resource_path;
		}
	} else {
		path = entry.path;
		if (path.begins_with("local://")) {
			scene_id = path.replace_first("local://", "");
			path = resource_path + "::" + scene_id;
			entry.path = path;
		}
		if (reuse_cached_internal(path)) {
			return OK;
		}
	}

	file->seek(entry.offset);
	ResourceChoice choice;
	const Error choose_err = choose_resource(read_string(), in_is_main, path, choice);
	if (choose_err != OK) {
		return choose_err;
	}
	if (choice.assign_identity) {
		assign_identity(*choice.resource.ptr(), path, scene_id);
	}
	if (!in_is_main) {
		internal_index_cache[path] = choice.resource;
	}

	PropertyTarget target;
	target.resource = choice.resource;
	target.missing_class = choice.missing_class;
	const Error property_err = read_properties(target);
	if (property_err != OK) {
		return property_err;
	}
	finish_resource(target, in_index);
	if (in_is_main) {
		file.unref();
		resource = choice.resource;
		resource->set_as_translation_remapped(false);
	}
	return OK;
}

Error BinaryResourceReader::choose_resource(const String &in_type, bool in_is_main, const String &in_path, ResourceChoice &out_choice) {
	if (in_is_main) {
		out_choice.resource = ResourceLoader::get_resource_ref_override(resource_path);
		if (out_choice.resource.is_valid()) {
			return OK;
		}
	}
	if (reuse_replaced(in_type, in_path, out_choice)) {
		return OK;
	}
	return instantiate_resource(in_type, out_choice);
}

bool BinaryResourceReader::reuse_replaced(const String &in_type, const String &in_path, ResourceChoice &out_choice) {
	if (options.cache_mode != ResourceFormatLoader::CACHE_MODE_REPLACE || !ResourceCache::has(in_path)) {
		return false;
	}
	const Ref<Resource> cached = ResourceCache::get_ref(in_path);
	if (cached.is_null() || cached->get_class() != in_type) {
		return false;
	}
	cached->reset_state();
	out_choice.resource = cached;
	out_choice.assign_identity = false;
	return true;
}

Error BinaryResourceReader::instantiate_resource(const String &in_type, ResourceChoice &out_choice) {
	Object *object = ClassRegistry::instantiate(in_type);
	if (!object) {
		if (!ResourceLoader::is_creating_missing_resources_if_class_unavailable_enabled()) {
			RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_CORRUPT, vformat("'%s': Resource of unrecognized type in file: '%s'.", resource_path, in_type));
		}
		// Keep the data under a stand-in, so that saving the file again loses nothing.
		out_choice.missing_class.instantiate();
		out_choice.missing_class->set_original_class(in_type);
		out_choice.missing_class->set_recording_properties(true);
		out_choice.resource = out_choice.missing_class;
		return OK;
	}
	Resource *created = Object::cast_to<Resource>(object);
	if (!created) {
		const String object_class = object->get_class();
		heap_delete(object);
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_CORRUPT, vformat("'%s': Resource type in resource field not a resource, type is: %s.", resource_path, object_class));
	}
	out_choice.resource = Ref<Resource>(created);
	return OK;
}

void BinaryResourceReader::assign_identity(Resource &io_resource, const String &in_path, const String &in_scene_id) const {
	if (!in_path.is_empty()) {
		if (options.cache_mode != ResourceFormatLoader::CACHE_MODE_IGNORE) {
			// Replacing covers a cached resource of another type at the same path.
			io_resource.set_path(in_path, options.cache_mode == ResourceFormatLoader::CACHE_MODE_REPLACE);
		} else {
			io_resource.set_path_cache(in_path);
		}
	}
	io_resource.set_scene_unique_id(in_scene_id);
}

Error BinaryResourceReader::read_properties(PropertyTarget &io_target) {
	const int count = file->get_32();
	for (int i = 0; i < count; i++) {
		const StringName name = read_name();
		if (name == StringName()) {
			RETURN_VALUE_AFTER_ERROR(ERR_FILE_CORRUPT);
		}
		Variant value;
		const Error err = read_value(value);
		if (err != OK) {
			return err;
		}
		apply_property(io_target, name, value);
	}
	// Bytes past the end read as zeros, and zeros parse as empty properties.
	// Without this check a body that was cut short would load without an error.
	RETURN_VALUE_IF_MSG(file->get_error() == ERR_FILE_EOF, ERR_FILE_CORRUPT, vformat("Premature end of file (EOF): '%s'.", resource_path));
	return OK;
}

void BinaryResourceReader::apply_property(PropertyTarget &io_target, const StringName &in_name, Variant &io_value) const {
	if (io_value.get_type() == Variant::OBJECT && io_target.missing_class.is_null() && ResourceLoader::is_creating_missing_resources_if_class_unavailable_enabled()) {
		// A stand-in for an unknown class cannot be assigned to a real property.
		// Its data is kept in the metadata instead.
		const Ref<MissingResource> stand_in = io_value;
		if (stand_in.is_valid()) {
			io_target.missing_properties[in_name] = stand_in;
			return;
		}
	}
	match_declared_type(*io_target.resource.ptr(), in_name, io_value);
	io_target.resource->set(in_name, io_value);
}

void BinaryResourceReader::match_declared_type(const Resource &in_resource, const StringName &in_name, Variant &io_value) const {
	const Variant::Type value_type = io_value.get_type();
	if (value_type != Variant::ARRAY && value_type != Variant::DICTIONARY) {
		return;
	}
	bool property_exists = false;
	const Variant declared = in_resource.get(in_name, &property_exists);
	if (!property_exists || declared.get_type() != value_type) {
		return;
	}
	// Files do not store the element types of a container, so the property decides them.
	if (value_type == Variant::ARRAY) {
		const Array saved = io_value;
		const Array wanted = declared;
		if (!saved.is_same_typed(wanted)) {
			io_value = Array(saved, wanted.get_element_type());
		}
		return;
	}
	const Dictionary saved = io_value;
	const Dictionary wanted = declared;
	if (!saved.is_same_typed(wanted)) {
		io_value = Dictionary(saved, wanted.get_key_type(), wanted.get_value_type());
	}
}

void BinaryResourceReader::finish_resource(PropertyTarget &io_target, int in_index) {
	if (io_target.missing_class.is_valid()) {
		io_target.missing_class->set_recording_properties(false);
	}
	if (!io_target.missing_properties.is_empty()) {
		io_target.resource->set_meta(META_MISSING_RESOURCES, io_target.missing_properties);
	}
#ifdef TOOLS_ENABLED
	io_target.resource->set_edited(false);
#endif
	if (options.progress) {
		*options.progress = (in_index + 1) / float(internal_resources.size());
	}
	loaded_resources.push_back(io_target.resource);
}

Error BinaryResourceReader::read_value(Variant &out_value) {
	using namespace BinaryResourceWire;
	switch (file->get_32()) {
		case TAG_NIL:
			out_value = Variant();
			break;
		case TAG_BOOL:
			out_value = bool(file->get_32());
			break;
		case TAG_INT:
			out_value = int(file->get_32());
			break;
		case TAG_INT64:
			out_value = int64_t(file->get_64());
			break;
		case TAG_FLOAT:
			out_value = file->get_real();
			break;
		case TAG_DOUBLE:
			out_value = file->get_double();
			break;
		case TAG_STRING:
			out_value = read_string();
			break;
		case TAG_STRING_NAME:
			out_value = StringName(read_string());
			break;
		case TAG_VECTOR2:
			out_value = read_real_record<Vector2>(file);
			break;
		case TAG_RECT2:
			out_value = read_real_record<Rect2>(file);
			break;
		case TAG_VECTOR3:
			out_value = read_real_record<Vector3>(file);
			break;
		case TAG_VECTOR4:
			out_value = read_real_record<Vector4>(file);
			break;
		case TAG_PLANE:
			out_value = read_real_record<Plane>(file);
			break;
		case TAG_QUATERNION:
			out_value = read_real_record<Quaternion>(file);
			break;
		case TAG_AABB:
			out_value = read_real_record<AABB>(file);
			break;
		case TAG_BASIS:
			out_value = read_real_record<Basis>(file);
			break;
		case TAG_TRANSFORM2D:
			out_value = read_real_record<Transform2D>(file);
			break;
		case TAG_TRANSFORM3D:
			out_value = read_real_record<Transform3D>(file);
			break;
		case TAG_PROJECTION:
			out_value = read_real_record<Projection>(file);
			break;
		case TAG_VECTOR2I:
			out_value = read_int_record<Vector2i>(file);
			break;
		case TAG_RECT2I:
			out_value = read_int_record<Rect2i>(file);
			break;
		case TAG_VECTOR3I:
			out_value = read_int_record<Vector3i>(file);
			break;
		case TAG_VECTOR4I:
			out_value = read_int_record<Vector4i>(file);
			break;
		case TAG_COLOR:
			out_value = read_color(file);
			break;
		case TAG_ENTITY_PATH:
			out_value = read_entity_path();
			break;
		case TAG_RID:
			// Saving an RID only keeps its number, so it comes back as an integer.
			out_value = file->get_32();
			break;
		case TAG_OBJECT:
			return read_object_reference(out_value);
		case TAG_CALLABLE:
			out_value = Callable();
			break;
		case TAG_SIGNAL:
			out_value = Signal();
			break;
		case TAG_DICTIONARY:
			return read_dictionary(out_value);
		case TAG_ARRAY:
			return read_array(out_value);
		case TAG_PACKED_BYTES:
			return read_packed_bytes(out_value);
		case TAG_PACKED_INT32S:
			return read_packed_plain<int32_t>(out_value);
		case TAG_PACKED_INT64S:
			return read_packed_plain<int64_t>(out_value);
		case TAG_PACKED_FLOAT32S:
			return read_packed_plain<float>(out_value);
		case TAG_PACKED_FLOAT64S:
			return read_packed_plain<double>(out_value);
		case TAG_PACKED_COLORS:
			return read_packed_plain<Color>(out_value);
		case TAG_PACKED_STRINGS:
			return read_packed_strings(out_value);
		case TAG_PACKED_VECTOR2S:
			return read_packed_reals<Vector2>(out_value);
		case TAG_PACKED_VECTOR3S:
			return read_packed_reals<Vector3>(out_value);
		case TAG_PACKED_VECTOR4S:
			return read_packed_reals<Vector4>(out_value);
		default:
			RETURN_VALUE_AFTER_ERROR(ERR_FILE_CORRUPT);
	}
	return OK;
}

EntityPath BinaryResourceReader::read_entity_path() {
	const int name_count = file->get_16();
	uint32_t subname_count = file->get_16();
	const bool absolute = subname_count & Wire::ABSOLUTE_PATH_BIT;
	subname_count &= ~Wire::ABSOLUTE_PATH_BIT;
	if (format_version < Wire::FORMAT_ENTITY_PATH_WITHOUT_PROPERTY) {
		subname_count += 1; // Older paths end in a property name, stored after the subnames.
	}
	Vector<StringName> names;
	Vector<StringName> subnames;
	for (int i = 0; i < name_count; i++) {
		names.push_back(read_name());
	}
	for (uint32_t i = 0; i < subname_count; i++) {
		subnames.push_back(read_name());
	}
	return EntityPath(names, subnames, absolute);
}

Error BinaryResourceReader::read_object_reference(Variant &out_value) {
	using namespace BinaryResourceWire;
	switch (file->get_32()) {
		case REF_NONE:
			return OK;
		case REF_INTERNAL:
			return read_internal_reference(out_value);
		case REF_EXTERNAL_PATH:
			read_external_path_reference(out_value);
			return OK;
		case REF_EXTERNAL_INDEX:
			return read_external_index_reference(out_value);
		default:
			RETURN_VALUE_AFTER_ERROR(ERR_FILE_CORRUPT);
	}
}

Error BinaryResourceReader::read_internal_reference(Variant &out_value) {
	const uint32_t index = file->get_32();
	String path;
	if (uses_named_scene_ids) {
		RETURN_VALUE_IF_BAD_INDEX(int(index), internal_resources.size(), ERR_PARSE_ERROR);
		path = internal_resources[index].path;
	} else {
		path = resource_path + "::" + itos(index);
	}
	// Internal resources are always taken from the cache filled while loading this file.
	const Ref<Resource> *cached = internal_index_cache.getptr(path);
	if (!cached) {
		PRINT_WARNING(vformat("Couldn't load resource (no cache): %s.", path));
		out_value = Variant();
		return OK;
	}
	out_value = *cached;
	return OK;
}

void BinaryResourceReader::read_external_path_reference(Variant &out_value) {
	// Files from before the external table store the type and path in place.
	const String type_name = read_string();
	String path = read_string();
	if (!path.contains("://") && path.is_relative_path()) {
		path = ProjectSettings::get_singleton()->localize_path(resource_path.get_base_dir().path_join(path));
	}
	if (options.remaps.has(path)) {
		path = options.remaps[path];
	}
	const Ref<Resource> loaded = ResourceLoader::load(path, type_name, options.external_cache_mode);
	if (loaded.is_null()) {
		PRINT_WARNING(vformat("Couldn't load resource: %s.", path));
	}
	out_value = loaded;
}

Error BinaryResourceReader::read_external_index_reference(Variant &out_value) {
	const int index = file->get_32();
	if (index < 0 || index >= external_resources.size()) {
		PRINT_WARNING("Broken external resource! (index out of size)");
		out_value = Variant();
		return OK;
	}
	const ExternalEntry &entry = external_resources[index];
	if (entry.load_token.is_null()) {
		// The load was refused earlier because missing dependencies are allowed.
		return OK;
	}
	Error err;
	const Ref<Resource> loaded = ResourceLoader::_load_complete(*entry.load_token.ptr(), &err);
	if (loaded.is_valid()) {
		out_value = loaded;
		return OK;
	}
	if (ResourceLoader::is_cleaning_tasks()) {
		return OK;
	}
	if (!ResourceLoader::get_abort_on_missing_resources()) {
		ResourceLoader::notify_dependency_error(resource_path, entry.path, entry.type);
		return OK;
	}
	RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_MISSING_DEPENDENCIES, vformat("Can't load dependency: '%s'.", entry.path));
}

Error BinaryResourceReader::read_dictionary(Variant &out_value) {
	const uint32_t count = file->get_32() & CONTAINER_COUNT_MASK;
	RETURN_VALUE_IF_MSG(!fits_in_file(count, MIN_DICTIONARY_PAIR_SIZE), ERR_FILE_CORRUPT, "Dictionary is longer than the rest of the file, corrupt binary resource.");
	Dictionary dictionary;
	for (uint32_t i = 0; i < count; i++) {
		Variant key;
		Variant value;
		const Error key_err = read_value(key);
		RETURN_VALUE_IF_MSG(key_err != OK, ERR_FILE_CORRUPT, "Error when trying to parse Variant.");
		const Error value_err = read_value(value);
		RETURN_VALUE_IF_MSG(value_err != OK, ERR_FILE_CORRUPT, "Error when trying to parse Variant.");
		dictionary[key] = value;
	}
	out_value = dictionary;
	return OK;
}

Error BinaryResourceReader::read_array(Variant &out_value) {
	const uint32_t count = file->get_32() & CONTAINER_COUNT_MASK;
	RETURN_VALUE_IF_MSG(!fits_in_file(count, MIN_VALUE_SIZE), ERR_FILE_CORRUPT, "Array is longer than the rest of the file, corrupt binary resource.");
	Array array;
	array.resize(count);
	for (uint32_t i = 0; i < count; i++) {
		Variant element;
		const Error err = read_value(element);
		RETURN_VALUE_IF_MSG(err != OK, ERR_FILE_CORRUPT, "Error when trying to parse Variant.");
		array[i] = element;
	}
	out_value = array;
	return OK;
}

Error BinaryResourceReader::read_packed_bytes(Variant &out_value) {
	const uint32_t count = file->get_32();
	RETURN_VALUE_IF_MSG(!fits_in_file(count, 1), ERR_FILE_CORRUPT, "Packed array is longer than the rest of the file, corrupt binary resource.");
	Vector<uint8_t> bytes;
	bytes.resize(count);
	file->get_buffer(bytes.ptrw(), count);
	Wire::skip_padding(file, count);
	out_value = bytes;
	return OK;
}

Error BinaryResourceReader::read_packed_strings(Variant &out_value) {
	const uint32_t count = file->get_32();
	RETURN_VALUE_IF_MSG(!fits_in_file(count, MIN_TABLE_STRING_SIZE), ERR_FILE_CORRUPT, "Packed array is longer than the rest of the file, corrupt binary resource.");
	Vector<String> strings;
	strings.resize(count);
	for (uint32_t i = 0; i < count; i++) {
		strings.write[i] = read_string();
	}
	out_value = strings;
	return OK;
}

// Bulk reads copy the bytes as they are. They ignore the byte order of the
// file, so packed arrays in big-endian files read back swapped, as before.
template <typename T>
Error BinaryResourceReader::read_packed_plain(Variant &out_value) {
	static_assert(std::is_trivially_copyable_v<T>);
	const uint32_t count = file->get_32();
	RETURN_VALUE_IF_MSG(!fits_in_file(count, sizeof(T)), ERR_FILE_CORRUPT, "Packed array is longer than the rest of the file, corrupt binary resource.");
	Vector<T> values;
	values.resize(count);
	file->get_buffer(reinterpret_cast<uint8_t *>(values.ptrw()), uint64_t(count) * sizeof(T));
	out_value = values;
	return OK;
}

template <typename T>
Error BinaryResourceReader::read_packed_reals(Variant &out_value) {
	static_assert(std::is_trivially_copyable_v<T>);
	constexpr uint64_t REALS_PER_ELEMENT = sizeof(T) / sizeof(real_t);
	static_assert(sizeof(T) == REALS_PER_ELEMENT * sizeof(real_t));
	const uint32_t count = file->get_32();
	RETURN_VALUE_IF_MSG(!fits_in_file(count, REALS_PER_ELEMENT * Wire::stored_real_size(file)), ERR_FILE_CORRUPT, "Packed array is longer than the rest of the file, corrupt binary resource.");
	Vector<T> values;
	values.resize(count);
	Wire::read_real_array(file, reinterpret_cast<real_t *>(values.ptrw()), uint64_t(count) * REALS_PER_ELEMENT);
	out_value = values;
	return OK;
}

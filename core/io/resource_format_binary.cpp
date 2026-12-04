/**************************************************************************/
/*  resource_format_binary.cpp                                            */

#include "core/io/resource_format_binary.h"

#include "core/config/project_settings.h"
#include "core/error/error_macros.h"
#include "core/io/binary_resource_reader.h"
#include "core/io/binary_resource_rewrite.h"
#include "core/io/binary_resource_wire.h"
#include "core/io/binary_resource_writer.h"
#include "core/object/class_registry.h"
#include "scene/resources/prefab.h"

namespace {

// Lists the extensions that the class registry reports, sorted and in lower case.
void append_sorted_lower(List<String> &io_extensions, List<String> *out_extensions) {
	io_extensions.sort();
	for (const String &extension : io_extensions) {
		out_extensions->push_back(extension.to_lower());
	}
}

// A prefab keeps its entities in a scene state. The classes of the entities
// and of the objects in their properties are only known once it is loaded.
void add_prefab_classes(const Ref<Resource> &in_prefab, HashSet<StringName> *out_classes) {
	const Ref<SceneState> state = Ref<Prefab>(in_prefab)->get_state();
	for (int entity = 0; entity < state->get_entity_count(); entity++) {
		const StringName entity_type = state->get_entity_type(entity);
		if (ClassRegistry::class_exists(entity_type)) {
			out_classes->insert(entity_type);
		}
		for (int property = 0; property < state->get_entity_property_count(entity); property++) {
			const Variant value = state->get_entity_property_value(entity, property);
			const Object *object = value.get_type() == Variant::OBJECT ? value.get_validated_object() : nullptr;
			if (object == nullptr) {
				continue;
			}
			const StringName object_class = object->get_class_name();
			if (ClassRegistry::class_exists(object_class)) {
				out_classes->insert(object_class);
			}
		}
	}
}

// The cache mode of the file itself and the one handed down to the resources it loads.
BinaryLoadOptions make_load_options(ResourceFormatLoader::CacheMode in_cache_mode, bool in_use_sub_threads, float *out_progress) {
	BinaryLoadOptions options;
	options.use_sub_threads = in_use_sub_threads;
	options.progress = out_progress;
	options.cache_mode = in_cache_mode;
	options.external_cache_mode = ResourceFormatLoader::CACHE_MODE_REUSE;
	if (in_cache_mode == ResourceFormatLoader::CACHE_MODE_IGNORE_DEEP) {
		options.cache_mode = ResourceFormatLoader::CACHE_MODE_IGNORE;
		options.external_cache_mode = in_cache_mode;
	} else if (in_cache_mode == ResourceFormatLoader::CACHE_MODE_REPLACE_DEEP) {
		options.cache_mode = ResourceFormatLoader::CACHE_MODE_REPLACE;
		options.external_cache_mode = in_cache_mode;
	}
	return options;
}

} // namespace

Ref<Resource> ResourceFormatLoaderBinary::load(const String &in_path, const String &in_original_path, Error *out_error, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	if (out_error) {
		*out_error = ERR_FILE_CANT_OPEN;
	}

	Error err = OK;
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ, &err);
	RETURN_VALUE_IF_MSG(err != OK, Ref<Resource>(), vformat("Cannot open file '%s'.", in_path));

	// A load that was redirected, for example to a cached copy, names its
	// resources after the original path.
	BinaryResourceReader reader(in_original_path.is_empty() ? in_path : in_original_path, make_load_options(in_cache_mode, in_use_sub_threads, out_progress));
	reader.open_for_load(file);
	err = reader.load();
	if (out_error) {
		*out_error = err;
	}
	return err == OK ? reader.get_resource() : Ref<Resource>();
}

void ResourceFormatLoaderBinary::get_recognized_extensions_for_type(const String &in_type, List<String> *out_extensions) const {
	if (in_type.is_empty()) {
		get_recognized_extensions(out_extensions);
		return;
	}
	// Native extensions are never stored as binary resources.
	if (in_type == "NativeExtension") {
		return;
	}
	List<String> extensions;
	ClassRegistry::get_extensions_for_type(in_type, &extensions);
	append_sorted_lower(extensions, out_extensions);
}

void ResourceFormatLoaderBinary::get_recognized_extensions(List<String> *out_extensions) const {
	List<String> extensions;
	ClassRegistry::get_resource_base_extensions(&extensions);
	append_sorted_lower(extensions, out_extensions);
}

bool ResourceFormatLoaderBinary::handles_type(const String &in_type) const {
	return true;
}

bool ResourceFormatLoaderBinary::has_custom_uid_support() const {
	return true;
}

String ResourceFormatLoaderBinary::get_resource_type(const String &in_path) const {
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ);
	return file.is_null() ? String() : BinaryResourceWire::peek_resource_type(file);
}

String ResourceFormatLoaderBinary::get_resource_script_class(const String &in_path) const {
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ);
	return file.is_null() ? String() : BinaryResourceWire::peek_script_class(file);
}

ResourceUID::ID ResourceFormatLoaderBinary::get_resource_uid(const String &in_path) const {
	if (!ClassRegistry::is_resource_extension(in_path.get_extension().to_lower())) {
		return ResourceUID::INVALID_ID;
	}
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ);
	if (file.is_null()) {
		return ResourceUID::INVALID_ID;
	}
	BinaryResourceReader reader(in_path);
	reader.open_header(file);
	return reader.get_status() == OK ? reader.get_uid() : ResourceUID::INVALID_ID;
}

void ResourceFormatLoaderBinary::get_dependencies(const String &in_path, List<String> *out_dependencies, bool in_add_types) {
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ);
	RETURN_IF_MSG(file.is_null(), vformat("Cannot open file '%s'.", in_path));

	BinaryResourceReader reader(in_path);
	reader.open_for_listing(file);
	reader.list_dependencies(out_dependencies, in_add_types);
}

void ResourceFormatLoaderBinary::get_classes_used(const String &in_path, HashSet<StringName> *out_classes) {
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ);
	RETURN_IF_MSG(file.is_null(), vformat("Cannot open file '%s'.", in_path));

	BinaryResourceReader listing_reader(in_path);
	listing_reader.open_for_listing(file);
	listing_reader.list_classes(out_classes);
	if (listing_reader.get_resource_type() != "Prefab") {
		return;
	}

	// The listing read the file to its end, so the prefab needs a fresh start.
	file->reopen(in_path, FileAccess::READ);
	BinaryResourceReader loading_reader(in_path);
	loading_reader.open_for_load(file);
	RETURN_IF(loading_reader.load() != OK);
	add_prefab_classes(loading_reader.get_resource(), out_classes);
}

Error ResourceFormatLoaderBinary::rename_dependencies(const String &in_path, const HashMap<String, String> &in_map) {
	return BinaryResourceRewrite::rename_dependencies(in_path, in_map);
}

Error ResourceFormatSaverBinary::save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags) {
	BinaryResourceWriter writer;
	return writer.save(ProjectSettings::get_singleton()->localize_path(in_path), in_resource, in_flags);
}

Error ResourceFormatSaverBinary::set_uid(const String &in_path, ResourceUID::ID in_uid) {
	return BinaryResourceRewrite::set_uid(ProjectSettings::get_singleton()->localize_path(in_path), in_uid);
}

bool ResourceFormatSaverBinary::recognize(const Ref<Resource> &in_resource) const {
	return true;
}

void ResourceFormatSaverBinary::get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *out_extensions) const {
	const String base = in_resource->get_base_extension().to_lower();
	out_extensions->push_back(base);
	if (base != "oresb") {
		out_extensions->push_back("oresb");
	}
}

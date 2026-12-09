/**************************************************************************/
/*  resource_format_text.cpp                                              */

#include "resource_format_text.h"

#include "core/config/project_settings.h"
#include "core/error/error_macros.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/class_registry.h"
#include "scene/resources/prefab.h"
#include "scene/resources/text_resource_reader.h"
#include "scene/resources/text_resource_writer.h"

ResourceFormatLoaderText *ResourceFormatLoaderText::singleton = nullptr;
ResourceFormatSaverText *ResourceFormatSaverText::singleton = nullptr;

static String text_localize(const String &p_path) {
	return ProjectSettings::get_singleton()->localize_path(p_path);
}

// Null when the file cannot be read, which callers report in their own way.
static Ref<FileAccess> text_open(const String &p_path) {
	return FileAccess::open(p_path, FileAccess::READ);
}

// The extensions this format reads, lower case.
static bool text_has_text_extension(const String &p_path) {
	const String extension = p_path.get_extension().to_lower();
	return extension == "oscn" || extension == "ores" || extension == "ograph";
}

// A deep mode carries on into the external resources. The others do not.
static TextResourceReader::LoadSettings text_load_settings(ResourceFormatLoader::CacheMode p_mode) {
	TextResourceReader::LoadSettings settings;
	switch (p_mode) {
		case ResourceFormatLoader::CACHE_MODE_IGNORE:
		case ResourceFormatLoader::CACHE_MODE_REUSE:
		case ResourceFormatLoader::CACHE_MODE_REPLACE: {
			settings.cache_mode = p_mode;
			settings.external_cache_mode = ResourceFormatLoader::CACHE_MODE_REUSE;
		} break;
		case ResourceFormatLoader::CACHE_MODE_IGNORE_DEEP: {
			settings.cache_mode = ResourceFormatLoader::CACHE_MODE_IGNORE;
			settings.external_cache_mode = p_mode;
		} break;
		case ResourceFormatLoader::CACHE_MODE_REPLACE_DEEP: {
			settings.cache_mode = ResourceFormatLoader::CACHE_MODE_REPLACE;
			settings.external_cache_mode = p_mode;
		} break;
	}
	return settings;
}

Ref<Resource> ResourceFormatLoaderText::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	if (out_error_arg) {
		*out_error_arg = ERR_CANT_OPEN;
	}

	Error err;
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ, &err);
	RETURN_VALUE_IF_MSG(err != OK, Ref<Resource>(), "Cannot open file '" + in_path + "'.");

	TextResourceReader::LoadSettings settings = text_load_settings(in_cache_mode);
	settings.use_sub_threads = in_use_sub_threads;
	settings.progress = out_progress;

	TextResourceReader reader(text_localize(in_original_path.is_empty() ? in_path : in_original_path));
	reader.configure(settings);
	reader.open(file);
	err = reader.load();
	if (out_error_arg) {
		*out_error_arg = err;
	}
	return err == OK ? reader.get_resource() : Ref<Resource>();
}

void ResourceFormatLoaderText::get_recognized_extensions_for_type(const String &in_type_arg, List<String> *in_extensions) const {
	if (in_type_arg.is_empty()) {
		get_recognized_extensions(in_extensions);
		return;
	}
	if (ClassRegistry::is_parent_class("Prefab", in_type_arg)) {
		in_extensions->push_back("oscn");
	}
	if (ClassRegistry::is_parent_class("GraphScript", in_type_arg)) {
		in_extensions->push_back("ograph");
	}
	// Scenes and native extensions never live in a `.ores` file.
	if (in_type_arg != "Prefab" && in_type_arg != "NativeExtension") {
		in_extensions->push_back("ores");
	}
}

void ResourceFormatLoaderText::get_recognized_extensions(List<String> *in_extensions) const {
	for (const char *extension : { "oscn", "ores", "ograph" }) {
		in_extensions->push_back(extension);
	}
}

bool ResourceFormatLoaderText::handles_type(const String &in_type_arg) const {
	return true;
}

void ResourceFormatLoaderText::get_classes_used(const String &in_path, HashSet<StringName> *out_classes) {
	const String type = get_resource_type(in_path);
	if (!type.is_empty()) {
		out_classes->insert(type);
	}

	const Ref<FileAccess> file = text_open(in_path);
	if (file.is_null()) {
		return;
	}
	TextResourceReader reader(text_localize(in_path));
	reader.open(file);
	reader.get_classes_used(out_classes);
}

String ResourceFormatLoaderText::get_resource_type(const String &in_path) const {
	const String extension = in_path.get_extension().to_lower();
	if (extension == "oscn") {
		return "Prefab";
	}
	if (extension == "ograph") {
		return "GraphScript";
	}
	if (extension != "ores") {
		return String();
	}

	// Only a resource file has to be read to learn its type.
	const Ref<FileAccess> file = text_open(in_path);
	if (file.is_null()) {
		return String();
	}
	TextResourceReader reader(text_localize(in_path));
	return reader.recognize(file);
}

String ResourceFormatLoaderText::get_resource_script_class(const String &in_path) const {
	if (!in_path.has_extension("ores")) {
		return String();
	}
	const Ref<FileAccess> file = text_open(in_path);
	if (file.is_null()) {
		return String();
	}
	TextResourceReader reader(text_localize(in_path));
	return reader.recognize_script_class(file);
}

ResourceUID::ID ResourceFormatLoaderText::get_resource_uid(const String &in_path) const {
	if (!text_has_text_extension(in_path)) {
		return ResourceUID::INVALID_ID;
	}
	const Ref<FileAccess> file = text_open(in_path);
	if (file.is_null()) {
		return ResourceUID::INVALID_ID;
	}
	TextResourceReader reader(text_localize(in_path));
	return reader.get_uid(file);
}

bool ResourceFormatLoaderText::has_custom_uid_support() const {
	return true;
}

void ResourceFormatLoaderText::get_dependencies(const String &in_path, List<String> *in_dependencies, bool in_add_types) {
	const Ref<FileAccess> file = text_open(in_path);
	if (file.is_null()) {
		RETURN_AFTER_ERROR();
	}
	TextResourceReader reader(text_localize(in_path));
	reader.get_dependencies(file, in_dependencies, in_add_types);
}

Error ResourceFormatLoaderText::rename_dependencies(const String &in_path, const HashMap<String, String> &in_map) {
	Error err = OK;
	// The file must be closed before the rewrite can take its place.
	{
		const Ref<FileAccess> file = text_open(in_path);
		if (file.is_null()) {
			RETURN_VALUE_AFTER_ERROR(ERR_CANT_OPEN);
		}
		// The rewrite copies the rest of the file from the file's own position,
		// so the stream must not read ahead.
		TextResourceReader reader(text_localize(in_path), false);
		err = reader.rename_dependencies(file, in_path, in_map);
	}

	const Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	if (err == OK && dir->file_exists(in_path + ".depren")) {
		dir->remove(in_path);
		dir->rename(in_path + ".depren", in_path);
	}
	return err;
}

Error ResourceFormatSaverText::save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags_arg) {
	if (in_path.ends_with(".oscn") && Ref<Prefab>(in_resource).is_null()) {
		return ERR_FILE_UNRECOGNIZED;
	}
	if (in_path.ends_with(".ograph") && !in_resource->is_class("GraphScript")) {
		return ERR_FILE_UNRECOGNIZED;
	}

	TextResourceWriter writer;
	return writer.save(in_path, in_resource, in_flags_arg);
}

Error ResourceFormatSaverText::set_uid(const String &in_path, ResourceUID::ID in_uid) {
	if (!text_has_text_extension(in_path)) {
		return ERR_FILE_UNRECOGNIZED;
	}

	const String local_path = text_localize(in_path);
	Error err = OK;
	// The file must be closed before the rewrite can take its place.
	{
		const Ref<FileAccess> file = text_open(in_path);
		if (file.is_null()) {
			RETURN_VALUE_AFTER_ERROR(ERR_CANT_OPEN);
		}
		TextResourceReader reader(local_path, false);
		err = reader.set_uid(file, in_uid);
	}

	if (err == OK) {
		const Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_RESOURCES);
		dir->remove(local_path);
		dir->rename(local_path + ".uidren", local_path);
	}
	return err;
}

// Any resource can be written as text.
bool ResourceFormatSaverText::recognize(const Ref<Resource> &in_resource) const {
	return true;
}

void ResourceFormatSaverText::get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) const {
	if (Ref<Prefab>(in_resource).is_valid()) {
		in_extensions->push_back("oscn");
	} else if (in_resource.is_valid() && in_resource->is_class("GraphScript")) {
		in_extensions->push_back("ograph");
	} else {
		in_extensions->push_back("ores");
	}
}

ResourceFormatSaverText::ResourceFormatSaverText() {
	singleton = this;
}

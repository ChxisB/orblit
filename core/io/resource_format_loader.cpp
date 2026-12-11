/**************************************************************************/
/*  resource_format_loader.cpp                                            */

#include "resource_format_loader.h"

#include "core/io/file_access.h"
#include "core/object/class_registry.h"

namespace {

// Loaders report extensions with or without the dot.
bool path_ends_in_extension(const String &in_path, const String &in_extension) {
	const String suffix = in_extension.begins_with(".") ? in_extension : "." + in_extension;
	return in_path.right(suffix.length()).nocasecmp_to(suffix) == 0;
}

} // namespace

bool ResourceFormatLoader::recognize_path(const String &in_path, const String &in_for_type) const {
	bool overridden_answer = false;
	if (ORBLIT_VIRTUAL_CALL(_recognize_path, in_path, in_for_type, overridden_answer)) {
		return overridden_answer;
	}

	List<String> extensions;
	if (in_for_type.is_empty()) {
		get_recognized_extensions(&extensions);
	} else {
		get_recognized_extensions_for_type(in_for_type, &extensions);
	}
	for (const String &extension : extensions) {
		if (path_ends_in_extension(in_path, extension)) {
			return true;
		}
	}
	return false;
}

bool ResourceFormatLoader::handles_type(const String &in_type_arg) const {
	bool handled = false;
	ORBLIT_VIRTUAL_CALL(_handles_type, in_type_arg, handled);
	return handled;
}

void ResourceFormatLoader::get_recognized_extensions(List<String> *in_extensions) const {
	PackedStringArray reported;
	ORBLIT_VIRTUAL_CALL(_get_recognized_extensions, reported);
	for (const String &extension : reported) {
		in_extensions->push_back(extension);
	}
}

void ResourceFormatLoader::get_recognized_extensions_for_type(const String &in_type_arg, List<String> *in_extensions) const {
	const bool applies = in_type_arg.is_empty() || handles_type(in_type_arg);
	if (applies) {
		get_recognized_extensions(in_extensions);
	}
}

bool ResourceFormatLoader::exists(const String &in_path) const {
	bool overridden_answer = false;
	if (ORBLIT_VIRTUAL_CALL(_exists, in_path, overridden_answer)) {
		return overridden_answer;
	}
	return FileAccess::exists(in_path);
}

String ResourceFormatLoader::get_resource_type(const String &in_path) const {
	String type;
	ORBLIT_VIRTUAL_CALL(_get_resource_type, in_path, type);
	return type;
}

String ResourceFormatLoader::get_resource_script_class(const String &in_path) const {
	String script_class;
	ORBLIT_VIRTUAL_CALL(_get_resource_script_class, in_path, script_class);
	return script_class;
}

void ResourceFormatLoader::get_classes_used(const String &in_path, HashSet<StringName> *out_classes) {
	Vector<String> names;
	if (!ORBLIT_VIRTUAL_CALL(_get_classes_used, in_path, names)) {
		// A format that cannot list them still knows the class of the resource itself.
		const String type = get_resource_type(in_path);
		if (!type.is_empty()) {
			names.push_back(type);
		}
	}
	for (const String &name : names) {
		out_classes->insert(name);
	}
}

void ResourceFormatLoader::get_dependencies(const String &in_path, List<String> *in_dependencies, bool in_add_types) {
	PackedStringArray reported;
	ORBLIT_VIRTUAL_CALL(_get_dependencies, in_path, in_add_types, reported);
	for (const String &dependency : reported) {
		in_dependencies->push_back(dependency);
	}
}

bool ResourceFormatLoader::has_custom_uid_support() const {
	return ORBLIT_VIRTUAL_IS_OVERRIDDEN(_get_resource_uid);
}

ResourceUID::ID ResourceFormatLoader::get_resource_uid(const String &in_path) const {
	if (!has_custom_uid_support()) {
		return read_uid_file(in_path);
	}
	int64_t custom = ResourceUID::INVALID_ID;
	ORBLIT_VIRTUAL_CALL(_get_resource_uid, in_path, custom);
	return custom;
}

ResourceUID::ID ResourceFormatLoader::read_uid_file(const String &in_path) {
	const Ref<FileAccess> file = FileAccess::open(in_path + ".uid", FileAccess::READ);
	if (file.is_null()) {
		return ResourceUID::INVALID_ID;
	}
	return ResourceUID::get_singleton()->text_to_id(file->get_line());
}

Error ResourceFormatLoader::rename_dependencies(const String &in_path, const HashMap<String, String> &in_map) {
	Dictionary renames;
	for (const KeyValue<String, String> &rename : in_map) {
		renames[rename.key] = rename.value;
	}

	Error outcome = OK;
	ORBLIT_VIRTUAL_CALL(_rename_dependencies, in_path, renames, outcome);
	return outcome;
}

Ref<Resource> ResourceFormatLoader::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	Variant outcome;
	if (!ORBLIT_VIRTUAL_CALL(_load, in_path, in_original_path, in_use_sub_threads, in_cache_mode, outcome)) {
		return Ref<Resource>();
	}

	// A script reports failure by returning an error code in place of the resource.
	const bool failed = outcome.get_type() == Variant::INT;
	if (out_error_arg) {
		*out_error_arg = failed ? (Error)outcome.operator int64_t() : OK;
	}
	return failed ? Ref<Resource>() : Ref<Resource>(outcome);
}

void ResourceFormatLoader::register_members() {
	BIND_ENUM_VALUE(CACHE_MODE_IGNORE);
	BIND_ENUM_VALUE(CACHE_MODE_REUSE);
	BIND_ENUM_VALUE(CACHE_MODE_REPLACE);
	BIND_ENUM_VALUE(CACHE_MODE_IGNORE_DEEP);
	BIND_ENUM_VALUE(CACHE_MODE_REPLACE_DEEP);

	ORBLIT_VIRTUAL_BIND(_get_recognized_extensions);
	ORBLIT_VIRTUAL_BIND(_recognize_path, "path", "type");
	ORBLIT_VIRTUAL_BIND(_handles_type, "type");
	ORBLIT_VIRTUAL_BIND(_get_resource_type, "path");
	ORBLIT_VIRTUAL_BIND(_get_resource_script_class, "path");
	ORBLIT_VIRTUAL_BIND(_get_resource_uid, "path");
	ORBLIT_VIRTUAL_BIND(_get_dependencies, "path", "add_types");
	ORBLIT_VIRTUAL_BIND(_rename_dependencies, "path", "renames");
	ORBLIT_VIRTUAL_BIND(_exists, "path");
	ORBLIT_VIRTUAL_BIND(_get_classes_used, "path");
	ORBLIT_VIRTUAL_BIND(_load, "path", "original_path", "use_sub_threads", "cache_mode");
}

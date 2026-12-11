/**************************************************************************/
/*  resource_loader.cpp                                                   */

#include "resource_loader.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/containers/rb_set.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_importer.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/message_queue.h"
#include "core/object/script_language.h"
#include "core/string/print_string.h"

Ref<ResourceFormatLoader> ResourceLoader::loader[ResourceLoader::MAX_LOADERS];
int ResourceLoader::loader_count = 0;

thread_local int ResourceLoader::load_nesting = 0;
thread_local HashMap<int, HashMap<String, Ref<Resource>>> ResourceLoader::res_ref_overrides;

ResourceLoaderImport ResourceLoader::import = nullptr;
ResourceLoadedCallback ResourceLoader::_loaded_callback = nullptr;
ResourceLoadErrorNotify ResourceLoader::err_notify = nullptr;
DependencyErrorNotify ResourceLoader::dep_err_notify = nullptr;
bool ResourceLoader::timestamp_on_load = false;
bool ResourceLoader::abort_on_missing_resource = true;
bool ResourceLoader::create_missing_resources_if_class_unavailable = false;

namespace {

// Import, remap and id files stand beside a resource, or in its place after export.
String listed_resource_name(const String &in_entry) {
	const bool stand_in = in_entry.ends_with(".import") || in_entry.ends_with(".remap") || in_entry.ends_with(".uid");
	return stand_in ? in_entry.substr(0, in_entry.rfind_char('.')) : in_entry;
}

} // namespace

ResourceFormatLoader *ResourceLoader::_loader_for(const String &in_path) {
	for (int i = 0; i < loader_count; i++) {
		if (loader[i]->recognize_path(in_path)) {
			return loader[i].ptr();
		}
	}
	return nullptr;
}

String ResourceLoader::_validate_local_path(const String &in_path) {
	const ResourceUID::ID uid = ResourceUID::get_singleton()->text_to_id(in_path);
	if (uid != ResourceUID::INVALID_ID) {
		return ResourceUID::get_singleton()->get_id_path(uid);
	}
	if (in_path.is_relative_path()) {
		return ("res://" + in_path).simplify_path();
	}
	return ProjectSettings::get_singleton()->localize_path(in_path);
}

String ResourceLoader::_resolve_path(const String &in_path) {
	return _path_remap(_validate_local_path(in_path));
}

Ref<Resource> ResourceLoader::_load(const String &in_path, const String &in_original_path, const String &in_type_hint, CacheMode in_cache_mode, Error *out_error_arg, bool in_use_sub_threads, float *out_progress) {
	const String &original_path = in_original_path.is_empty() ? in_path : in_original_path;
	load_nesting++;
	print_verbose(vformat("Loading resource: %s remapped: %s", in_path, _path_remap(in_path)));

	// The first format that both takes the file and reads it wins.
	bool recognized = false;
	Ref<Resource> loaded;
	for (int i = 0; i < loader_count && loaded.is_null(); i++) {
		if (loader[i]->recognize_path(in_path, in_type_hint)) {
			recognized = true;
			loaded = loader[i]->load(in_path, original_path, out_error_arg, in_use_sub_threads, out_progress, in_cache_mode);
		}
	}

	res_ref_overrides.erase(load_nesting);
	load_nesting--;

	if (loaded.is_null()) {
		print_verbose(vformat("Failed loading resource: %s", in_path));
		return _report_load_failure(in_path, in_type_hint, recognized, out_error_arg);
	}
	return loaded;
}

// Says why nothing was loaded and stores the matching error. The result is always empty.
Ref<Resource> ResourceLoader::_report_load_failure(const String &in_path, const String &in_type_hint, bool in_recognized, Error *out_error_arg) {
	bool found = in_recognized;
#ifdef TOOLS_ENABLED
	// The editor knows the format but the file is not imported, or the importer would have taken it.
	if (Engine::get_singleton()->is_editor_hint() && ResourceFormatImporter::get_singleton()->get_importer_by_file(in_path).is_valid()) {
		found = true;
		_store_error(out_error_arg, ERR_FILE_NOT_FOUND);
	}
#endif
	RETURN_VALUE_IF_MSG(found, Ref<Resource>(), vformat("Failed loading resource: %s.", in_path));

	const String expected_type = !in_type_hint.is_empty() ? in_type_hint : "unknown";
#ifdef TOOLS_ENABLED
	if (!FileAccess::create(FileAccess::ACCESS_RESOURCES)->file_exists(in_path)) {
		_store_error(out_error_arg, ERR_FILE_NOT_FOUND);
		RETURN_VALUE_AFTER_ERROR_MSG(Ref<Resource>(), vformat("Resource file not found: %s (expected type: %s)", in_path, expected_type));
	}
#endif
	_store_error(out_error_arg, ERR_FILE_UNRECOGNIZED);
	RETURN_VALUE_AFTER_ERROR_MSG(Ref<Resource>(), vformat("No loader found for resource: %s (expected type: %s)", in_path, expected_type));
}

bool ResourceLoader::exists(const String &in_path, const String &in_type_hint) {
	const String local_path = _validate_local_path(in_path);
	if (ResourceCache::has(local_path)) {
		return true;
	}

	const String path = _path_remap(local_path);
	for (int i = 0; i < loader_count; i++) {
		if (loader[i]->recognize_path(path, in_type_hint) && loader[i]->exists(path)) {
			return true;
		}
	}
	return false;
}

// Every format is asked, whether or not it takes the file. The first answer counts.
String ResourceLoader::_first_answer(const String &in_path, String (ResourceFormatLoader::*in_question)(const String &) const) {
	const String local_path = _validate_local_path(in_path);
	for (int i = 0; i < loader_count; i++) {
		const String answer = (loader[i].ptr()->*in_question)(local_path);
		if (!answer.is_empty()) {
			return answer;
		}
	}
	return "";
}

String ResourceLoader::get_resource_type(const String &in_path) {
	return _first_answer(in_path, &ResourceFormatLoader::get_resource_type);
}

String ResourceLoader::get_resource_script_class(const String &in_path) {
	return _first_answer(in_path, &ResourceFormatLoader::get_resource_script_class);
}

void ResourceLoader::get_classes_used(const String &in_path, HashSet<StringName> *out_classes) {
	ResourceFormatLoader *format = _loader_for(_validate_local_path(in_path));
	if (format) {
		format->get_classes_used(in_path, out_classes);
	}
}

void ResourceLoader::get_dependencies(const String &in_path, List<String> *in_dependencies, bool in_add_types) {
	const String path = _resolve_path(in_path);
	for (int i = 0; i < loader_count; i++) {
		if (loader[i]->recognize_path(path)) {
			loader[i]->get_dependencies(path, in_dependencies, in_add_types);
		}
	}
}

Error ResourceLoader::rename_dependencies(const String &in_path, const HashMap<String, String> &in_map) {
	const String path = _resolve_path(in_path);
	ResourceFormatLoader *format = _loader_for(path);
	// A file no format takes has nothing to rename.
	return format ? format->rename_dependencies(path, in_map) : OK;
}

ResourceUID::ID ResourceLoader::get_resource_uid(const String &in_path) {
	const String local_path = _validate_local_path(in_path);
	if (!Engine::get_singleton()->is_editor_hint()) {
		return ResourceUID::get_singleton()->get_path_id(local_path);
	}

	bool recognized = false;
	for (int i = 0; i < loader_count; i++) {
		// A format without ids of its own opens a .uid file. Asking only takers saves opens.
		if (loader[i]->recognize_path(local_path)) {
			recognized = true;
			const ResourceUID::ID id = loader[i]->get_resource_uid(local_path);
			if (id != ResourceUID::INVALID_ID) {
				return id;
			}
		}
	}
	// A .uid file still names a resource no format knows, as when its extension is off.
	return recognized ? ResourceUID::ID(ResourceUID::INVALID_ID) : ResourceFormatLoader::read_uid_file(local_path);
}

bool ResourceLoader::should_create_uid_file(const String &in_path) {
	const String local_path = _validate_local_path(in_path);
	if (FileAccess::exists(local_path + ".uid")) {
		return false;
	}
	const ResourceFormatLoader *format = _loader_for(local_path);
	return format && !format->has_custom_uid_support();
}

// The import questions go to the format of the remapped file, about the path as asked.

bool ResourceLoader::is_imported(const String &in_path) {
	const ResourceFormatLoader *format = _loader_for(_resolve_path(in_path));
	return format && format->is_imported(in_path);
}

bool ResourceLoader::is_import_valid(const String &in_path) {
	const ResourceFormatLoader *format = _loader_for(_resolve_path(in_path));
	return format && format->is_import_valid(in_path);
}

String ResourceLoader::get_import_group_file(const String &in_path) {
	const ResourceFormatLoader *format = _loader_for(_resolve_path(in_path));
	return format ? format->get_import_group_file(in_path) : String();
}

Vector<String> ResourceLoader::list_directory(const String &in_directory) {
	Ref<DirAccess> dir = DirAccess::open(in_directory);
	if (dir.is_null() || dir->list_dir_begin() != OK) {
		return Vector<String>();
	}

	RBSet<String> listed; // Sorted, and a resource with stand-ins appears once.
	for (String entry = dir->get_next(); !entry.is_empty(); entry = dir->get_next()) {
		if (dir->current_is_dir()) {
			if (entry != "." && entry != "..") {
				listed.insert(entry + "/");
			}
			continue;
		}
		const String name = listed_resource_name(entry);
		if (_loader_for(in_directory.path_join(name))) {
			listed.insert(name);
		}
	}

	Vector<String> ret;
	for (const String &name : listed) {
		ret.push_back(name);
	}
	return ret;
}

void ResourceLoader::add_resource_format_loader(Ref<ResourceFormatLoader> in_format_loader, bool in_at_front) {
	RETURN_IF(in_format_loader.is_null());
	RETURN_IF(loader_count >= MAX_LOADERS);

	const int position = in_at_front ? 0 : loader_count;
	for (int i = loader_count; i > position; i--) {
		loader[i] = loader[i - 1];
	}
	loader[position] = in_format_loader;
	loader_count++;
}

void ResourceLoader::remove_resource_format_loader(Ref<ResourceFormatLoader> in_format_loader) {
	RETURN_IF(in_format_loader.is_null());

	int i = 0;
	while (i < loader_count && loader[i] != in_format_loader) {
		i++;
	}
	RETURN_IF(i >= loader_count);

	// Close the gap, keeping the order formats are asked in.
	for (; i < loader_count - 1; ++i) {
		loader[i] = loader[i + 1];
	}
	loader[loader_count - 1].unref();
	--loader_count;
}

void ResourceLoader::get_recognized_extensions_for_type(const String &in_type_arg, List<String> *in_extensions) {
	for (int i = 0; i < loader_count; i++) {
		loader[i]->get_recognized_extensions_for_type(in_type_arg, in_extensions);
	}
}

Ref<ResourceFormatLoader> ResourceLoader::_find_custom_resource_format_loader(const String &in_path) {
	for (int i = 0; i < loader_count; ++i) {
		ScriptInstance *instance = loader[i]->get_script_instance();
		if (instance && instance->get_script()->get_path() == in_path) {
			return loader[i];
		}
	}
	return Ref<ResourceFormatLoader>();
}

bool ResourceLoader::add_custom_resource_format_loader(const String &in_script_path) {
	if (_find_custom_resource_format_loader(in_script_path).is_valid()) {
		return false;
	}

	const Ref<Resource> res = load(in_script_path);
	RETURN_VALUE_IF(res.is_null(), false);
	RETURN_VALUE_IF(!res->is_class("Script"), false);

	const Ref<Script> script = res;
	const StringName base_type = script->get_instance_base_type();
	const bool valid_type = ClassRegistry::is_parent_class(base_type, "ResourceFormatLoader");
	RETURN_VALUE_IF_MSG(!valid_type, false, vformat("Failed to add a custom resource loader, script '%s' does not inherit 'ResourceFormatLoader'.", in_script_path));

	Object *obj = ClassRegistry::instantiate(base_type);
	RETURN_VALUE_IF_NULL_MSG(obj, false, vformat("Failed to add a custom resource loader, cannot instantiate '%s'.", base_type));

	Ref<ResourceFormatLoader> format = Object::cast_to<ResourceFormatLoader>(obj);
	format->set_script(script);
	add_resource_format_loader(format);
	return true;
}

void ResourceLoader::add_custom_loaders() {
	// A script becomes a format by declaring a global class that extends ResourceFormatLoader.
	const String format_class = ResourceFormatLoader::get_static_class_name();
	LocalVector<StringName> global_classes;
	ScriptSystem::get_global_class_list(global_classes);

	for (const StringName &name : global_classes) {
		if (ScriptSystem::get_global_class_native_base(name) == format_class) {
			add_custom_resource_format_loader(ScriptSystem::get_global_class_path(name));
		}
	}
}

void ResourceLoader::remove_custom_loaders() {
	// Removing shifts the array, so collect them first.
	Vector<Ref<ResourceFormatLoader>> scripted;
	for (int i = 0; i < loader_count; ++i) {
		if (loader[i]->get_script_instance()) {
			scripted.push_back(loader[i]);
		}
	}
	for (const Ref<ResourceFormatLoader> &format : scripted) {
		remove_resource_format_loader(format);
	}
}

Ref<Resource> ResourceLoader::ensure_resource_ref_override_for_outer_load(const String &in_path, const String &in_res_type) {
	RETURN_VALUE_IF(load_nesting == 0, Ref<Resource>()); // Only a nested load has an outer one.
	const String local_path = _validate_local_path(in_path);
	HashMap<String, Ref<Resource>> &overrides = res_ref_overrides[load_nesting - 1];
	if (const Ref<Resource> *known = overrides.getptr(local_path)) {
		return *known;
	}

	Object *obj = ClassRegistry::instantiate(in_res_type);
	RETURN_VALUE_IF_NULL(obj, Ref<Resource>());
	Ref<Resource> res(obj);
	if (res.is_null()) {
		heap_delete(obj);
		RETURN_VALUE_AFTER_ERROR(Ref<Resource>());
	}
	overrides[local_path] = res;
	return res;
}

Ref<Resource> ResourceLoader::get_resource_ref_override(const String &in_path) {
	ASSERT_IN_DEV_BUILD(in_path == _validate_local_path(in_path));
	const HashMap<String, Ref<Resource>> *level = res_ref_overrides.getptr(load_nesting);
	const Ref<Resource> *found = level ? level->getptr(in_path) : nullptr;
	return found ? *found : Ref<Resource>();
}

void ResourceLoader::notify_load_error(const String &in_err) {
	if (err_notify) {
		MessageQueue::get_main_singleton()->push_callable(static_callable(err_notify).bind(in_err));
	}
}

void ResourceLoader::notify_dependency_error(const String &in_path, const String &in_dependency, const String &in_type_arg) {
	if (!dep_err_notify) {
		return;
	}
	if (Thread::is_main_thread()) {
		dep_err_notify(in_path, in_dependency, in_type_arg);
	} else {
		MessageQueue::get_main_singleton()->push_callable(static_callable(dep_err_notify).bind(in_path, in_dependency, in_type_arg));
	}
}

void ResourceLoader::set_load_callback(ResourceLoadedCallback in_callback) {
	_loaded_callback = in_callback;
}

void ResourceLoader::set_create_missing_resources_if_class_unavailable(bool in_enable) {
	create_missing_resources_if_class_unavailable = in_enable;
}

void ResourceLoader::initialize() {}

void ResourceLoader::finalize() {}

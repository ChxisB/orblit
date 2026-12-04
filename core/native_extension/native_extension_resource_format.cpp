/**************************************************************************/
/*  native_extension_resource_format.cpp                                  */

#include "native_extension_resource_format.h"

#include "core/native_extension/native_extension_manager.h"
#include "core/object/class_registry.h"

Ref<Resource> NativeExtensionResourceLoader::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	// We can't have two NativeExtension resource object representing the same library, because
	// loading (or unloading) a NativeExtension affects global data. So, we need reuse the same
	// object if one has already been loaded (even if caching is disabled at the resource
	// loader level).
	NativeExtensionManager *manager = NativeExtensionManager::get_singleton();
	if (manager->is_extension_loaded(in_path)) {
		return manager->get_extension(in_path);
	}

	Ref<NativeExtension> lib;
	Error err = load_native_extension_resource(in_path, lib);
	if (err != OK && out_error_arg) {
		// Errors already logged in load_native_extension_resource().
		*out_error_arg = err;
	}
	return lib;
}

void NativeExtensionResourceLoader::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("oext");
}

bool NativeExtensionResourceLoader::handles_type(const String &in_type_arg) const {
	return in_type_arg == "NativeExtension";
}

String NativeExtensionResourceLoader::get_resource_type(const String &in_path) const {
	if (in_path.has_extension("oext")) {
		return "NativeExtension";
	}
	return "";
}

Error NativeExtensionResourceLoader::load_native_extension_resource(const String &in_path, Ref<NativeExtension> &in_extension) {
	RETURN_VALUE_IF_MSG(in_extension.is_valid() && in_extension->is_library_open(), ERR_ALREADY_IN_USE, "Cannot load NativeExtension resource into already opened library.");

	NativeExtensionManager *extension_manager = NativeExtensionManager::get_singleton();

	NativeExtensionManager::LoadStatus status = extension_manager->load_extension(in_path);
	if (status != NativeExtensionManager::LOAD_STATUS_OK && status != NativeExtensionManager::LOAD_STATUS_ALREADY_LOADED) {
		// Errors already logged in load_extension().
		return FAILED;
	}

	in_extension = extension_manager->get_extension(in_path);
	return OK;
}

#ifdef TOOLS_ENABLED
void NativeExtensionResourceLoader::get_classes_used(const String &in_path, HashSet<StringName> *out_classes) {
	Ref<NativeExtension> gdext = ResourceLoader::load(in_path);
	if (gdext.is_null()) {
		return;
	}

	for (const StringName class_name : gdext->get_classes_used()) {
		if (ClassRegistry::class_exists(class_name)) {
			out_classes->insert(class_name);
		}
	}
}
#endif // TOOLS_ENABLED

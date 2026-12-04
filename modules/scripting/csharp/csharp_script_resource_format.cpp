/**************************************************************************/
/*  csharp_script_resource_format.cpp                                     */

#include "csharp_script_resource_format.h"

#include "host/dotnet_host_cache.h"

#include "core/io/file_access.h"

#ifdef TOOLS_ENABLED
static bool _create_project_solution_if_needed() {
	CRASH_IF(CSharpLanguage::get_singleton()->get_orblitsharp_editor() == nullptr);
	return CSharpLanguage::get_singleton()->get_orblitsharp_editor()->call("CreateProjectSolutionIfNeeded");
}
#endif

Ref<Resource> ResourceFormatLoaderCSharpScript::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	if (out_error_arg) {
		*out_error_arg = ERR_FILE_CANT_OPEN;
	}

	// TODO ignore anything inside bin/ and obj/ in tools builds?

	String real_path = in_path;
	if (in_path.begins_with("csharp://")) {
		// This is a virtual path used by generic types, extract the real path.
		real_path = "res://" + in_path.trim_prefix("csharp://");
		real_path = real_path.substr(0, real_path.rfind_char(':'));
	}

	Ref<CSharpScript> scr;

	if (DotNetHostCache::orblit_api_cache_updated) {
		DotNetHostCache::managed_callbacks.ScriptManagerBridge_GetOrCreateScriptBridgeForPath(&in_path, &scr);
		RETURN_VALUE_IF_MSG(scr.is_null(), Ref<Resource>(), "Could not create C# script '" + real_path + "'.");
	} else {
		scr.instantiate();
	}

#ifdef DEBUG_ENABLED
	Error err = scr->load_source_code(real_path);
	RETURN_VALUE_IF_MSG(err != OK, Ref<Resource>(), "Cannot load C# script file '" + real_path + "'.");
#endif // DEBUG_ENABLED

	// Only one instance of a C# script is allowed to exist.
	RETURN_VALUE_IF_MSG(!scr->get_path().is_empty() && scr->get_path() != in_original_path, Ref<Resource>(),
			"The C# script path is different from the path it was registered in the C# dictionary.");

	Ref<Resource> existing = ResourceCache::get_ref(in_path);
	switch (in_cache_mode) {
		case ResourceFormatLoader::CACHE_MODE_IGNORE:
		case ResourceFormatLoader::CACHE_MODE_IGNORE_DEEP:
			break;
		case ResourceFormatLoader::CACHE_MODE_REUSE:
			if (existing.is_null()) {
				scr->set_path(in_original_path);
			} else {
				scr = existing;
			}
			break;
		case ResourceFormatLoader::CACHE_MODE_REPLACE:
		case ResourceFormatLoader::CACHE_MODE_REPLACE_DEEP:
			scr->set_path(in_original_path, true);
			break;
	}

	scr->reload();

	if (out_error_arg) {
		*out_error_arg = OK;
	}

	return scr;
}

void ResourceFormatLoaderCSharpScript::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("cs");
}

bool ResourceFormatLoaderCSharpScript::handles_type(const String &in_type_arg) const {
	return in_type_arg == "Script" || in_type_arg == CSharpLanguage::get_singleton()->get_type();
}

String ResourceFormatLoaderCSharpScript::get_resource_type(const String &in_path) const {
	return in_path.has_extension("cs") ? CSharpLanguage::get_singleton()->get_type() : "";
}

Error ResourceFormatSaverCSharpScript::save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags_arg) {
	Ref<CSharpScript> sqscr = in_resource;
	RETURN_VALUE_IF(sqscr.is_null(), ERR_INVALID_PARAMETER);

	String source = sqscr->get_source_code();

#ifdef TOOLS_ENABLED
	if (!FileAccess::exists(in_path)) {
		// The file does not yet exist, let's assume the user just created this script. In such
		// cases we need to check whether the solution and csproj were already created or not.
		if (!_create_project_solution_if_needed()) {
			PRINT_ERROR("C# project could not be created; cannot add file: '" + in_path + "'.");
		}
	}
#endif

	{
		Error err;
		Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &err);
		RETURN_VALUE_IF_MSG(err != OK, err, "Cannot save C# script file '" + in_path + "'.");

		file->store_string(source);

		if (file->get_error() != OK && file->get_error() != ERR_FILE_EOF) {
			return ERR_CANT_CREATE;
		}
	}

#ifdef TOOLS_ENABLED
	if (ScriptSystem::is_reload_scripts_on_save_enabled()) {
		CSharpLanguage::get_singleton()->reload_tool_script(in_resource);
	}
#endif

	return OK;
}

void ResourceFormatSaverCSharpScript::get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) const {
	if (Object::cast_to<CSharpScript>(in_resource.ptr())) {
		in_extensions->push_back("cs");
	}
}

bool ResourceFormatSaverCSharpScript::recognize(const Ref<Resource> &in_resource) const {
	return Object::cast_to<CSharpScript>(in_resource.ptr()) != nullptr;
}

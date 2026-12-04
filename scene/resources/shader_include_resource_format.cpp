/**************************************************************************/
/*  shader_include_resource_format.cpp                                    */

#include "shader_include_resource_format.h"

#include "core/io/file_access.h"
#include "scene/resources/shader_include.h"

// ResourceFormatLoaderShaderInclude

Ref<Resource> ResourceFormatLoaderShaderInclude::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	if (out_error_arg) {
		*out_error_arg = ERR_FILE_CANT_OPEN;
	}

	Error error = OK;
	Vector<uint8_t> buffer = FileAccess::get_file_as_bytes(in_path, &error);
	RETURN_VALUE_IF_MSG(error, nullptr, "Cannot load shader include: " + in_path);

	String str;
	if (buffer.size() > 0) {
		error = str.append_utf8((const char *)buffer.ptr(), buffer.size());
		RETURN_VALUE_IF_MSG(error, nullptr, "Cannot parse shader include: " + in_path);
	}

	Ref<ShaderInclude> shader_inc;
	shader_inc.instantiate();

	shader_inc->set_include_path(in_path);
	shader_inc->set_code(str);

	if (out_error_arg) {
		*out_error_arg = OK;
	}

	return shader_inc;
}

void ResourceFormatLoaderShaderInclude::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("oshaderinc");
}

bool ResourceFormatLoaderShaderInclude::handles_type(const String &in_type_arg) const {
	return (in_type_arg == "ShaderInclude");
}

String ResourceFormatLoaderShaderInclude::get_resource_type(const String &in_path) const {
	if (in_path.has_extension("oshaderinc")) {
		return "ShaderInclude";
	}
	return "";
}

// ResourceFormatSaverShaderInclude

Error ResourceFormatSaverShaderInclude::save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags_arg) {
	Ref<ShaderInclude> shader_inc = in_resource;
	RETURN_VALUE_IF(shader_inc.is_null(), ERR_INVALID_PARAMETER);

	String source = shader_inc->get_code();

	Error error;
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &error);

	RETURN_VALUE_IF_MSG(error, error, "Cannot save shader include '" + in_path + "'.");

	file->store_string(source);
	if (file->get_error() != OK && file->get_error() != ERR_FILE_EOF) {
		return ERR_CANT_CREATE;
	}

	return OK;
}

void ResourceFormatSaverShaderInclude::get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) const {
	const ShaderInclude *shader_inc = Object::cast_to<ShaderInclude>(*in_resource);
	if (shader_inc != nullptr) {
		in_extensions->push_back("oshaderinc");
	}
}

bool ResourceFormatSaverShaderInclude::recognize(const Ref<Resource> &in_resource) const {
	return in_resource->get_class_name() == "ShaderInclude"; //only shader, not inherited
}

/**************************************************************************/
/*  shader_resource_format.cpp                                            */

#include "shader_resource_format.h"

#include "core/io/file_access.h"
#include "scene/resources/shader.h"

Ref<Resource> ResourceFormatLoaderShader::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	if (out_error_arg) {
		*out_error_arg = ERR_FILE_CANT_OPEN;
	}

	Error error = OK;
	Vector<uint8_t> buffer = FileAccess::get_file_as_bytes(in_path, &error);
	RETURN_VALUE_IF_MSG(error, nullptr, "Cannot load shader: " + in_path);

	String str;
	if (buffer.size() > 0) {
		error = str.append_utf8((const char *)buffer.ptr(), buffer.size());
		RETURN_VALUE_IF_MSG(error, nullptr, "Cannot parse shader: " + in_path);
	}

	Ref<Shader> shader;
	shader.instantiate();

	shader->set_include_path(in_path);
	shader->set_code(str);

	if (out_error_arg) {
		*out_error_arg = OK;
	}

	return shader;
}

void ResourceFormatLoaderShader::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("oshader");
}

bool ResourceFormatLoaderShader::handles_type(const String &in_type_arg) const {
	return (in_type_arg == "Shader");
}

String ResourceFormatLoaderShader::get_resource_type(const String &in_path) const {
	if (in_path.has_extension("oshader")) {
		return "Shader";
	}
	return "";
}

Error ResourceFormatSaverShader::save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags_arg) {
	Ref<Shader> shader = in_resource;
	RETURN_VALUE_IF(shader.is_null(), ERR_INVALID_PARAMETER);

	String source = shader->get_code();

	Error err;
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &err);

	RETURN_VALUE_IF_MSG(err, err, "Cannot save shader '" + in_path + "'.");

	file->store_string(source);
	if (file->get_error() != OK && file->get_error() != ERR_FILE_EOF) {
		return ERR_CANT_CREATE;
	}

	return OK;
}

void ResourceFormatSaverShader::get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) const {
	if (const Shader *shader = Object::cast_to<Shader>(*in_resource)) {
		if (shader->is_text_shader()) {
			in_extensions->push_back("oshader");
		}
	}
}

bool ResourceFormatSaverShader::recognize(const Ref<Resource> &in_resource) const {
	return in_resource->get_class_name() == "Shader"; //only shader, not inherited
}

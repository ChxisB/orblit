/**************************************************************************/
/*  json_resource_format.cpp                                              */

#include "json_resource_format.h"

#include "core/config/engine.h"
#include "core/io/file_access.h"
#include "core/io/json.h"

Ref<Resource> ResourceFormatLoaderJSON::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	if (out_error_arg) {
		*out_error_arg = ERR_FILE_CANT_OPEN;
	}

	if (!FileAccess::exists(in_path)) {
		if (out_error_arg) {
			*out_error_arg = ERR_FILE_NOT_FOUND;
		}
		return Ref<Resource>();
	}

	Ref<JSON> json;
	json.instantiate();

	Error err = json->parse(FileAccess::get_file_as_string(in_path), Engine::get_singleton()->is_editor_hint());
	if (err != OK) {
		String err_text = "Error parsing JSON file at '" + in_path + "', on line " + itos(json->get_error_line()) + ": " + json->get_error_message();

		if (Engine::get_singleton()->is_editor_hint()) {
			// If running on editor, still allow opening the JSON so the code editor can edit it.
			PRINT_WARNING(err_text);
		} else {
			if (out_error_arg) {
				*out_error_arg = err;
			}
			PRINT_ERROR(err_text);
			return Ref<Resource>();
		}
	}

	if (out_error_arg) {
		*out_error_arg = OK;
	}

	return json;
}

void ResourceFormatLoaderJSON::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("json");
}

bool ResourceFormatLoaderJSON::handles_type(const String &in_type_arg) const {
	return (in_type_arg == "JSON");
}

String ResourceFormatLoaderJSON::get_resource_type(const String &in_path) const {
	if (in_path.has_extension("json")) {
		return "JSON";
	}
	return "";
}

Error ResourceFormatSaverJSON::save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags_arg) {
	Ref<JSON> json = in_resource;
	RETURN_VALUE_IF(json.is_null(), ERR_INVALID_PARAMETER);

	String source = json->get_parsed_text().is_empty() ? JSON::stringify(json->get_data(), "\t", false, true) : json->get_parsed_text();

	Error err;
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &err);

	RETURN_VALUE_IF_MSG(err, err, vformat("Cannot save json '%s'.", in_path));

	file->store_string(source);
	if (file->get_error() != OK && file->get_error() != ERR_FILE_EOF) {
		return ERR_CANT_CREATE;
	}

	return OK;
}

void ResourceFormatSaverJSON::get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) const {
	Ref<JSON> json = in_resource;
	if (json.is_valid()) {
		in_extensions->push_back("json");
	}
}

bool ResourceFormatSaverJSON::recognize(const Ref<Resource> &in_resource) const {
	return in_resource->get_class_name() == "JSON"; //only json, not inherited
}

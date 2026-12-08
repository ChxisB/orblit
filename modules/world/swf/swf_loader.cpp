/**************************************************************************/
/*  swf_loader.cpp                                                        */

#include "swf_loader.h"

#include "swf_movie.h"

#include "core/io/file_access.h"

Ref<Resource> ResourceFormatLoaderSwf::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	Error err = OK;
	const Vector<uint8_t> bytes = FileAccess::get_file_as_bytes(in_path, &err);
	Ref<SwfMovie> movie;
	if (err == OK) {
		movie.instantiate();
		err = movie->load_bytes(bytes);
	}
	if (out_error_arg) {
		*out_error_arg = err;
	}
	RETURN_VALUE_IF_MSG(err != OK, Ref<Resource>(), vformat("Cannot load the SWF file '%s': %s.", in_path, error_names[err]));
	return movie;
}

void ResourceFormatLoaderSwf::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("swf");
}

bool ResourceFormatLoaderSwf::handles_type(const String &in_type_arg) const {
	return in_type_arg == "SwfMovie";
}

String ResourceFormatLoaderSwf::get_resource_type(const String &in_path) const {
	return in_path.has_extension("swf") ? "SwfMovie" : "";
}

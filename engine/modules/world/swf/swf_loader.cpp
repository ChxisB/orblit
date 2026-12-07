/**************************************************************************/
/*  swf_loader.cpp                                                        */

#include "swf_loader.h"

#include "swf_movie.h"

#include "core/io/file_access.h"

Ref<Resource> ResourceFormatLoaderSwf::load(const String &p_path, const String &p_original_path, Error *r_error, bool p_use_sub_threads, float *r_progress, CacheMode p_cache_mode) {
	Error err = OK;
	const Vector<uint8_t> bytes = FileAccess::get_file_as_bytes(p_path, &err);
	Ref<SwfMovie> movie;
	if (err == OK) {
		movie.instantiate();
		err = movie->load_bytes(bytes);
	}
	if (r_error) {
		*r_error = err;
	}
	ERR_FAIL_COND_V_MSG(err != OK, Ref<Resource>(), vformat("Cannot load the SWF file '%s': %s.", p_path, error_names[err]));
	return movie;
}

void ResourceFormatLoaderSwf::get_recognized_extensions(List<String> *p_extensions) const {
	p_extensions->push_back("swf");
}

bool ResourceFormatLoaderSwf::handles_type(const String &p_type) const {
	return p_type == "SwfMovie";
}

String ResourceFormatLoaderSwf::get_resource_type(const String &p_path) const {
	return p_path.has_extension("swf") ? "SwfMovie" : "";
}

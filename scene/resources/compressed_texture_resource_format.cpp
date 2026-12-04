/**************************************************************************/
/*  compressed_texture_resource_format.cpp                                */

#include "compressed_texture_resource_format.h"

#include "scene/resources/compressed_texture.h"

Ref<Resource> ResourceFormatLoaderCompressedTexture2D::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	Ref<CompressedTexture2D> st;
	st.instantiate();
	Error err = st->load(in_path);
	if (out_error_arg) {
		*out_error_arg = err;
	}
	if (err != OK) {
		return Ref<Resource>();
	}

	return st;
}

void ResourceFormatLoaderCompressedTexture2D::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("ctex");
}

bool ResourceFormatLoaderCompressedTexture2D::handles_type(const String &in_type_arg) const {
	return in_type_arg == "CompressedTexture2D";
}

String ResourceFormatLoaderCompressedTexture2D::get_resource_type(const String &in_path) const {
	if (in_path.has_extension("ctex")) {
		return "CompressedTexture2D";
	}
	return "";
}

Ref<Resource> ResourceFormatLoaderCompressedTextureLayered::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	Ref<CompressedTextureLayered> ct;
	if (in_path.has_extension("ctexarray")) {
		Ref<CompressedTexture2DArray> c;
		c.instantiate();
		ct = c;
	} else if (in_path.has_extension("ccube")) {
		Ref<CompressedCubemap> c;
		c.instantiate();
		ct = c;
	} else if (in_path.has_extension("ccubearray")) {
		Ref<CompressedCubemapArray> c;
		c.instantiate();
		ct = c;
	} else {
		if (out_error_arg) {
			*out_error_arg = ERR_FILE_UNRECOGNIZED;
		}
		return Ref<Resource>();
	}
	Error err = ct->load(in_path);
	if (out_error_arg) {
		*out_error_arg = err;
	}
	if (err != OK) {
		return Ref<Resource>();
	}

	return ct;
}

void ResourceFormatLoaderCompressedTextureLayered::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("ctexarray");
	in_extensions->push_back("ccube");
	in_extensions->push_back("ccubearray");
}

bool ResourceFormatLoaderCompressedTextureLayered::handles_type(const String &in_type_arg) const {
	return in_type_arg == "CompressedTexture2DArray" || in_type_arg == "CompressedCubemap" || in_type_arg == "CompressedCubemapArray";
}

String ResourceFormatLoaderCompressedTextureLayered::get_resource_type(const String &in_path) const {
	if (in_path.has_extension("ctexarray")) {
		return "CompressedTexture2DArray";
	}
	if (in_path.has_extension("ccube")) {
		return "CompressedCubemap";
	}
	if (in_path.has_extension("ccubearray")) {
		return "CompressedCubemapArray";
	}
	return "";
}

Ref<Resource> ResourceFormatLoaderCompressedTexture3D::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	Ref<CompressedTexture3D> st;
	st.instantiate();
	Error err = st->load(in_path);
	if (out_error_arg) {
		*out_error_arg = err;
	}
	if (err != OK) {
		return Ref<Resource>();
	}

	return st;
}

void ResourceFormatLoaderCompressedTexture3D::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("ctex3d");
}

bool ResourceFormatLoaderCompressedTexture3D::handles_type(const String &in_type_arg) const {
	return in_type_arg == "CompressedTexture3D";
}

String ResourceFormatLoaderCompressedTexture3D::get_resource_type(const String &in_path) const {
	if (in_path.has_extension("ctex3d")) {
		return "CompressedTexture3D";
	}
	return "";
}

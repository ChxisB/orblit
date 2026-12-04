/**************************************************************************/
/*  image_resource_format.cpp                                             */

#include "image_resource_format.h"

Ref<Resource> ResourceFormatLoaderImage::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ);
	if (f.is_null()) {
		if (out_error_arg) {
			*out_error_arg = ERR_CANT_OPEN;
		}
		return Ref<Resource>();
	}

	uint8_t header[4] = { 0, 0, 0, 0 };
	f->get_buffer(header, 4);

	bool unrecognized = header[0] != 'G' || header[1] != 'D' || header[2] != 'I' || header[3] != 'M';
	if (unrecognized) {
		if (out_error_arg) {
			*out_error_arg = ERR_FILE_UNRECOGNIZED;
		}
		RETURN_VALUE_AFTER_ERROR(Ref<Resource>());
	}

	String extension = f->get_pascal_string();

	int idx = -1;

	for (int i = 0; i < ImageLoader::loader.size(); i++) {
		if (ImageLoader::loader[i]->recognize(extension)) {
			idx = i;
			break;
		}
	}

	if (idx == -1) {
		if (out_error_arg) {
			*out_error_arg = ERR_FILE_UNRECOGNIZED;
		}
		RETURN_VALUE_AFTER_ERROR(Ref<Resource>());
	}

	Ref<Image> image;
	image.instantiate();

	Error err = ImageLoader::loader.write[idx]->load_image(image, f);

	if (err != OK) {
		if (out_error_arg) {
			*out_error_arg = err;
		}
		return Ref<Resource>();
	}

	if (out_error_arg) {
		*out_error_arg = OK;
	}

	return image;
}

void ResourceFormatLoaderImage::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("image");
}

bool ResourceFormatLoaderImage::handles_type(const String &in_type_arg) const {
	return in_type_arg == "Image";
}

String ResourceFormatLoaderImage::get_resource_type(const String &in_path) const {
	return in_path.get_extension().to_lower() == "image" ? "Image" : String();
}

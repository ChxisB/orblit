/**************************************************************************/
/*  image_loader.cpp                                                      */

#include "image_loader.h"

#include "core/object/class_registry.h"

void ImageFormatLoader::register_members() {
	BIND_FLAG_VALUE(FLAG_NONE);
	BIND_FLAG_VALUE(FLAG_FORCE_LINEAR);
	BIND_FLAG_VALUE(FLAG_CONVERT_COLORS);
}

bool ImageFormatLoader::recognize(const String &in_extension) const {
	List<String> extensions;
	get_recognized_extensions(&extensions);
	for (const String &E : extensions) {
		if (E.nocasecmp_to(in_extension) == 0) {
			return true;
		}
	}

	return false;
}

Error ImageFormatLoaderExtension::load_image(Ref<Image> in_image_arg, Ref<FileAccess> in_fileaccess, BitField<ImageFormatLoader::LoaderFlags> in_flags_arg, float in_scale) {
	Error err = ERR_UNAVAILABLE;
	ORBLIT_VIRTUAL_CALL(_load_image, in_image_arg, in_fileaccess, in_flags_arg, in_scale, err);
	return err;
}

void ImageFormatLoaderExtension::get_recognized_extensions(List<String> *in_extension) const {
	PackedStringArray ext;
	if (ORBLIT_VIRTUAL_CALL(_get_recognized_extensions, ext)) {
		for (int i = 0; i < ext.size(); i++) {
			in_extension->push_back(ext[i]);
		}
	}
}

void ImageFormatLoaderExtension::add_format_loader() {
	ImageLoader::add_image_format_loader(this);
}

void ImageFormatLoaderExtension::remove_format_loader() {
	ImageLoader::remove_image_format_loader(this);
}

void ImageFormatLoaderExtension::register_members() {
	ORBLIT_VIRTUAL_BIND(_get_recognized_extensions);
	ORBLIT_VIRTUAL_BIND(_load_image, "image", "fileaccess", "flags", "scale");
	ClassRegistry::bind_method(D_METHOD("add_format_loader"), &ImageFormatLoaderExtension::add_format_loader);
	ClassRegistry::bind_method(D_METHOD("remove_format_loader"), &ImageFormatLoaderExtension::remove_format_loader);
}

Error ImageLoader::load_image(const String &in_file, Ref<Image> in_image_arg, Ref<FileAccess> in_custom, BitField<ImageFormatLoader::LoaderFlags> in_flags_arg, float in_scale) {
	RETURN_VALUE_IF_MSG(in_image_arg.is_null(), ERR_INVALID_PARAMETER, "Can't load an image: invalid Image object.");
	const String file = ResourceUID::ensure_path(in_file);

	Ref<FileAccess> f = in_custom;
	if (f.is_null()) {
		Error err;
		f = FileAccess::open(file, FileAccess::READ, &err);
		RETURN_VALUE_IF_MSG(f.is_null(), err, vformat("Error opening file '%s'.", file));
	}

	String extension = file.get_extension();

	for (int i = 0; i < loader.size(); i++) {
		if (!loader[i]->recognize(extension)) {
			continue;
		}
		Error err = loader.write[i]->load_image(in_image_arg, f, in_flags_arg, in_scale);
		if (err != OK) {
			PRINT_ERROR(vformat("Error loading image: '%s'.", file));
		}

		if (err != ERR_FILE_UNRECOGNIZED) {
			return err;
		}
	}

	return ERR_FILE_UNRECOGNIZED;
}

void ImageLoader::get_recognized_extensions(List<String> *in_extensions) {
	for (int i = 0; i < loader.size(); i++) {
		loader[i]->get_recognized_extensions(in_extensions);
	}
}

Ref<ImageFormatLoader> ImageLoader::recognize(const String &in_extension) {
	for (int i = 0; i < loader.size(); i++) {
		if (loader[i]->recognize(in_extension)) {
			return loader[i];
		}
	}

	return nullptr;
}

void ImageLoader::add_image_format_loader(Ref<ImageFormatLoader> in_loader) {
	loader.push_back(in_loader);
}

void ImageLoader::remove_image_format_loader(Ref<ImageFormatLoader> in_loader) {
	loader.erase(in_loader);
}

void ImageLoader::cleanup() {
	while (loader.size()) {
		remove_image_format_loader(loader[0]);
	}
}

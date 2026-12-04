/**************************************************************************/
/*  resource_importer_image.cpp                                           */

#include "resource_importer_image.h"

#include "core/io/file_access.h"
#include "core/io/image_loader.h"

String ResourceImporterImage::get_importer_name() const {
	return "image";
}

String ResourceImporterImage::get_visible_name() const {
	return "Image";
}

void ResourceImporterImage::get_recognized_extensions(List<String> *in_extensions) const {
	ImageLoader::get_recognized_extensions(in_extensions);
}

String ResourceImporterImage::get_save_extension() const {
	return "image";
}

String ResourceImporterImage::get_resource_type() const {
	return "Image";
}

bool ResourceImporterImage::get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	return true;
}

int ResourceImporterImage::get_preset_count() const {
	return 0;
}

String ResourceImporterImage::get_preset_name(int in_idx_arg) const {
	return String();
}

void ResourceImporterImage::get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset) const {
}

Error ResourceImporterImage::import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files, Variant *out_metadata) {
	Ref<FileAccess> f = FileAccess::open(in_source_file, FileAccess::READ);

	RETURN_VALUE_IF_MSG(f.is_null(), ERR_CANT_OPEN, "Cannot open file from path '" + in_source_file + "'.");
	uint64_t len = f->get_length();

	Vector<uint8_t> data;
	data.resize(len);

	f->get_buffer(data.ptrw(), len);

	f = FileAccess::open(in_save_path + ".image", FileAccess::WRITE);
	RETURN_VALUE_IF_MSG(f.is_null(), ERR_CANT_CREATE, "Cannot create file in path '" + in_save_path + ".image'.");

	//save the header GDIM
	const uint8_t header[4] = { 'G', 'D', 'I', 'M' };
	f->store_buffer(header, 4);
	//SAVE the extension (so it can be recognized by the loader later
	f->store_pascal_string(in_source_file.get_extension().to_lower());
	//SAVE the actual image
	f->store_buffer(data.ptr(), len);

	return OK;
}

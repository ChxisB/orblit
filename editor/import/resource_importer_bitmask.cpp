/**************************************************************************/
/*  resource_importer_bitmask.cpp                                         */

#include "resource_importer_bitmask.h"

#include "core/io/image.h"
#include "core/io/image_loader.h"
#include "core/io/resource_saver.h"
#include "scene/resources/bit_map.h"

String ResourceImporterBitMap::get_importer_name() const {
	return "bitmap";
}

String ResourceImporterBitMap::get_visible_name() const {
	return "BitMap";
}

void ResourceImporterBitMap::get_recognized_extensions(List<String> *in_extensions) const {
	ImageLoader::get_recognized_extensions(in_extensions);
}

String ResourceImporterBitMap::get_save_extension() const {
	return "oresb";
}

String ResourceImporterBitMap::get_resource_type() const {
	return "BitMap";
}

bool ResourceImporterBitMap::get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	return true;
}

int ResourceImporterBitMap::get_preset_count() const {
	return 0;
}

String ResourceImporterBitMap::get_preset_name(int in_idx_arg) const {
	return String();
}

void ResourceImporterBitMap::get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset) const {
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "create_from", PROPERTY_HINT_ENUM, "Black & White,Alpha"), 0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "threshold", PROPERTY_HINT_RANGE, "0,1,0.01"), 0.5));
}

Error ResourceImporterBitMap::import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files, Variant *out_metadata) {
	int create_from = in_options["create_from"];
	float threshold = in_options["threshold"];
	Ref<Image> image;
	image.instantiate();
	RETURN_IF_ERROR(ImageLoader::load_image(in_source_file, image));

	int w = image->get_width();
	int h = image->get_height();

	Ref<BitMap> bitmap;
	bitmap.instantiate();
	bitmap->create(Size2(w, h));

	for (int i = 0; i < h; i++) {
		for (int j = 0; j < w; j++) {
			bool bit;
			Color c = image->get_pixel(j, i);
			if (create_from == 0) { //b&W
				bit = c.get_v() > threshold;
			} else {
				bit = c.a > threshold;
			}

			bitmap->set_bit(j, i, bit);
		}
	}

	return ResourceSaver::save(bitmap, in_save_path + ".oresb");
}

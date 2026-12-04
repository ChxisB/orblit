/**************************************************************************/
/*  bmp_register.cpp                                                      */

#include "bmp_register.h"

#include "image_loader_bmp.h"

static Ref<ImageLoaderBMP> image_loader_bmp;

void initialize_bmp_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	image_loader_bmp.instantiate();
	ImageLoader::add_image_format_loader(image_loader_bmp);
}

void uninitialize_bmp_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	ImageLoader::remove_image_format_loader(image_loader_bmp);
	image_loader_bmp.unref();
}

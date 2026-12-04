/**************************************************************************/
/*  jpg_register.cpp                                                      */

#include "jpg_register.h"

#include "image_loader_libjpeg_turbo.h"
#include "movie_writer_mjpeg.h"

#include "core/object/class_registry.h"

static Ref<ImageLoaderLibJPEGTurbo> image_loader_libjpeg_turbo;
static MovieWriterMJPEG *writer_mjpeg = nullptr;

void initialize_jpg_module(ModuleInitializationLevel in_level) {
	switch (in_level) {
		case MODULE_INITIALIZATION_LEVEL_SYSTEMS: {
			if constexpr (ORBLIT_IS_CLASS_ENABLED(MovieWriterMJPEG)) {
				writer_mjpeg = heap_new(MovieWriterMJPEG);
				MovieWriter::add_writer(writer_mjpeg);
			}
		} break;

		case MODULE_INITIALIZATION_LEVEL_SCENE: {
			image_loader_libjpeg_turbo.instantiate();
			ImageLoader::add_image_format_loader(image_loader_libjpeg_turbo);
		} break;

		default:
			break;
	}
}

void uninitialize_jpg_module(ModuleInitializationLevel in_level) {
	switch (in_level) {
		case MODULE_INITIALIZATION_LEVEL_SCENE: {
			ImageLoader::remove_image_format_loader(image_loader_libjpeg_turbo);
			image_loader_libjpeg_turbo.unref();
		} break;

		case MODULE_INITIALIZATION_LEVEL_SYSTEMS: {
			if constexpr (ORBLIT_IS_CLASS_ENABLED(MovieWriterMJPEG)) {
				heap_delete(writer_mjpeg);
			}
		} break;

		default:
			break;
	}
}

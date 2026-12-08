/**************************************************************************/
/*  swf_register.cpp                                                      */

#include "swf_register.h"

#include "swf_loader.h"
#include "swf_movie.h"
#include "swf_player.h"

#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"

static Ref<ResourceFormatLoaderSwf> resource_loader_swf;

void initialize_swf_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(SwfMovie);
	ORBLIT_REGISTER_CLASS(SwfPlayer2D);

	resource_loader_swf.instantiate();
	ResourceLoader::add_resource_format_loader(resource_loader_swf);
}

void uninitialize_swf_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ResourceLoader::remove_resource_format_loader(resource_loader_swf);
	resource_loader_swf.unref();
}

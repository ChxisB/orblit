/**************************************************************************/
/*  texture_streaming_register.cpp                                        */

#include "texture_streaming_register.h"

#include "texture_streaming.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"

#include "modules/register_module_types.h"

static TextureStreaming *_texture_streaming_server = nullptr;

void initialize_texture_streaming_module(ModuleInitializationLevel in_level) {
	if (in_level == MODULE_INITIALIZATION_LEVEL_CORE) {
		TextureStreaming::register_project_settings();
	}

	if (in_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		ORBLIT_REGISTER_CLASS(TextureStreaming);

		_texture_streaming_server = heap_new(TextureStreaming);
		Engine::get_singleton()->add_singleton(Engine::Singleton("TextureStreaming", TextureStreaming::get_singleton()));
	}
}

void uninitialize_texture_streaming_module(ModuleInitializationLevel in_level) {
	if (in_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		if (_texture_streaming_server) {
			heap_delete(_texture_streaming_server);
		}
	}
}

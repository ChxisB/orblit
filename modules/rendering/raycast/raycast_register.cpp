/**************************************************************************/
/*  raycast_register.cpp                                                  */

#include "raycast_register.h"

#include "lightmap_raycaster_embree.h"
#include "raycast_occlusion_cull.h"
#include "static_raycaster_embree.h"

RaycastOcclusionCull *raycast_occlusion_cull = nullptr;

void initialize_raycast_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

#ifdef TOOLS_ENABLED
	LightmapRaycasterEmbree::make_default_raycaster();
	StaticRaycasterEmbree::make_default_raycaster();
#endif
	raycast_occlusion_cull = heap_new(RaycastOcclusionCull);
}

void uninitialize_raycast_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	heap_delete(raycast_occlusion_cull);
#ifdef TOOLS_ENABLED
	StaticRaycasterEmbree::free();
#endif
}

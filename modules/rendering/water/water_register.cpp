/**************************************************************************/
/*  water_register.cpp                                                    */

#include "water_register.h"

#include "buoyancy_3d.h"
#include "river_3d.h"
#include "water_3d.h"
#include "water_system.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"

static WaterSystem *water_system = nullptr;

void initialize_water_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(WaterSystem);
	ORBLIT_REGISTER_CLASS(Water3D);
	ORBLIT_REGISTER_CLASS(River3D);
#ifndef PHYSICS_SPATIAL_DISABLED
	ORBLIT_REGISTER_CLASS(Buoyancy3D);
#endif // PHYSICS_SPATIAL_DISABLED

	water_system = heap_new(WaterSystem);
	Engine::get_singleton()->add_singleton(Engine::Singleton("WaterSystem", WaterSystem::get_singleton()));
}

void uninitialize_water_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	if (water_system) {
		heap_delete(water_system);
		water_system = nullptr;
	}
}

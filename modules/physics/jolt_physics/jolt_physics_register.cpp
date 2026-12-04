/**************************************************************************/
/*  jolt_physics_register.cpp                                             */

#include "jolt_physics_register.h"

#include "jolt_globals.h"
#include "jolt_physics_system_spatial.h"
#include "jolt_project_settings.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "systems/physics_spatial/physics_system_spatial_manager.h"
#include "systems/physics_spatial/physics_system_spatial_wrap_mt.h"

PhysicsSystem3D *create_jolt_physics_system() {
#ifdef THREADS_ENABLED
	bool run_on_separate_thread = GET_PROJECT_SETTING("physics/spatial/run_on_separate_thread");
#else
	bool run_on_separate_thread = false;
#endif

	JoltPhysicsSystem3D *physics_system = heap_new(JoltPhysicsSystem3D(run_on_separate_thread));

	return heap_new(PhysicsSystem3DWrapMT(physics_system, run_on_separate_thread));
}

void initialize_jolt_physics_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SYSTEMS) {
		return;
	}

	jolt_initialize();
	PhysicsSystem3DManager::get_singleton()->register_system(PhysicsSystem3DManager::JOLT_PHYSICS_NAME, static_callable(&create_jolt_physics_system));
	JoltProjectSettings::register_settings();
}

void uninitialize_jolt_physics_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SYSTEMS) {
		return;
	}

	jolt_deinitialize();
}

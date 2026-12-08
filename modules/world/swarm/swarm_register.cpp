/**************************************************************************/
/*  swarm_register.cpp                                                    */

#include "swarm_register.h"

#include "swarm_anchor.h"
#include "swarm_schedule.h"
#include "swarm_system.h"
#include "swarm_template.h"
#include "swarm_view.h"
#include "swarm_world.h"

#include "core/config/project_settings.h"
#include "core/object/class_registry.h"

void initialize_swarm_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(SwarmWorld);
	ORBLIT_REGISTER_CLASS(SwarmSystem);
	ORBLIT_REGISTER_ABSTRACT_CLASS(SwarmSchedule);
	ORBLIT_REGISTER_CLASS(SwarmTemplate);
	ORBLIT_REGISTER_CLASS(SwarmAnchor);
	ORBLIT_REGISTER_CLASS(SwarmView);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::BOOL, SwarmSchedule::PARALLEL_SETTING), true);
}

void uninitialize_swarm_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}

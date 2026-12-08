/**************************************************************************/
/*  swarm_register.cpp                                                    */

#include "swarm_register.h"

#include "swarm_anchor.h"
#include "swarm_debugger.h"
#include "swarm_lifetime_system.h"
#include "swarm_motion_system.h"
#include "swarm_schedule.h"
#include "swarm_system.h"
#include "swarm_template.h"
#include "swarm_view.h"
#include "swarm_world.h"

#include "core/config/project_settings.h"
#include "core/object/class_registry.h"

#ifdef TOOLS_ENABLED
#include "editor/swarm_editor_plugin.h"
#endif

void initialize_swarm_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		ORBLIT_REGISTER_CLASS(SwarmWorld);
		ORBLIT_REGISTER_CLASS(SwarmSystem);
		ORBLIT_REGISTER_CLASS(SwarmMotionSystem);
		ORBLIT_REGISTER_CLASS(SwarmLifetimeSystem);
		ORBLIT_REGISTER_ABSTRACT_CLASS(SwarmSchedule);
		ORBLIT_REGISTER_CLASS(SwarmTemplate);
		ORBLIT_REGISTER_CLASS(SwarmAnchor);
		ORBLIT_REGISTER_CLASS(SwarmView);

		GLOBAL_DEF(PropertyInfo(Variant::BOOL, SwarmSchedule::PARALLEL_SETTING), true);
		SwarmDebugger::initialize();
	}
#ifdef TOOLS_ENABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		EditorPlugins::add_by_type<SwarmEditorPlugin>();
	}
#endif
}

void uninitialize_swarm_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		SwarmDebugger::deinitialize();
	}
}

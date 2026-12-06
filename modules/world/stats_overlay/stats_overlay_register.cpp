/**************************************************************************/
/*  stats_overlay_register.cpp                                            */

#include "stats_overlay_register.h"

#include "stats_overlay.h"

#include "core/object/class_registry.h"

void initialize_stats_overlay_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(StatsOverlay);
}

void uninitialize_stats_overlay_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}

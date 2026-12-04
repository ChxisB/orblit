/**************************************************************************/
/*  text_system_fallback_register.cpp                                     */

#include "text_system_fallback_register.h"

#include "text_system_fallback.h"

#include "core/object/class_registry.h"

void initialize_text_system_fallback_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SYSTEMS) {
		return;
	}

	ORBLIT_REGISTER_CLASS(TextSystemFallback);
	TextSystemManager *tsman = TextSystemManager::get_singleton();
	if (tsman) {
		Ref<TextSystemFallback> ts;
		ts.instantiate();
		tsman->add_interface(ts);
	}
}

void uninitialize_text_system_fallback_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SYSTEMS) {
		return;
	}
}

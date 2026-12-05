/**************************************************************************/
/*  game_test_register.cpp                                                */

#include "game_test_register.h"

#include "game_test_loop.h"
#include "test_case.h"

#include "core/object/class_registry.h"

void initialize_game_test_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(TestCase);
	ORBLIT_REGISTER_CLASS(GameTestLoop);
}

void uninitialize_game_test_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}

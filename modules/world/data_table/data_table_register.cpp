/**************************************************************************/
/*  data_table_register.cpp                                               */

#include "data_table_register.h"

#include "data_table.h"

#include "core/object/class_registry.h"

void initialize_data_table_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(DataTable);
}

void uninitialize_data_table_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}

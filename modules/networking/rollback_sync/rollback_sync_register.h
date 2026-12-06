/**************************************************************************/
/*  rollback_sync_register.h                                              */

#pragma once

#include "modules/register_module_types.h"

void initialize_rollback_sync_module(ModuleInitializationLevel in_level);
void uninitialize_rollback_sync_module(ModuleInitializationLevel in_level);

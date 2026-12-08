/**************************************************************************/
/*  failover_sync_register.h                                              */

#pragma once

#include "modules/register_module_types.h"

void initialize_failover_sync_module(ModuleInitializationLevel in_level);
void uninitialize_failover_sync_module(ModuleInitializationLevel in_level);

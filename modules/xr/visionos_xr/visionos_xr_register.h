/**************************************************************************/
/*  visionos_xr_register.h                                                */

#pragma once

#ifdef VISIONOS_ENABLED

#include "modules/register_module_types.h"

void initialize_visionos_xr_module(ModuleInitializationLevel in_level);
void uninitialize_visionos_xr_module(ModuleInitializationLevel in_level);

#endif

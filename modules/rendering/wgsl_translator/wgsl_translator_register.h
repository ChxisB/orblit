/**************************************************************************/
/*  wgsl_translator_register.h                                            */

#pragma once

#include "modules/register_module_types.h"

void initialize_wgsl_translator_module(ModuleInitializationLevel in_level);
void uninitialize_wgsl_translator_module(ModuleInitializationLevel in_level);

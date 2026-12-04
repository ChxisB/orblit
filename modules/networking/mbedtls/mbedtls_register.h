/**************************************************************************/
/*  mbedtls_register.h                                                    */

#pragma once

#include "modules/register_module_types.h"

void initialize_mbedtls_module(ModuleInitializationLevel in_level);
void uninitialize_mbedtls_module(ModuleInitializationLevel in_level);

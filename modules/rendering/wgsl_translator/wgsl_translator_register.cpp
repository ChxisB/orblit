/**************************************************************************/
/*  wgsl_translator_register.cpp                                          */

#include "wgsl_translator_register.h"

// The translator is a plain function, so there is nothing to register. The module system needs the pair.
void initialize_wgsl_translator_module(ModuleInitializationLevel in_level) {}

void uninitialize_wgsl_translator_module(ModuleInitializationLevel in_level) {}

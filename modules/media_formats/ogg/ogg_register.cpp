/**************************************************************************/
/*  ogg_register.cpp                                                      */

#include "ogg_register.h"

#include "ogg_packet_sequence.h"

#include "core/object/class_registry.h"

void initialize_ogg_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	ORBLIT_REGISTER_CLASS(OggPacketSequence);
	ORBLIT_REGISTER_CLASS(OggPacketSequencePlayback);
}

void uninitialize_ogg_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}

/**************************************************************************/
/*  network_session_register.cpp                                          */

#include "network_session_register.h"

#include "network_session.h"
#include "network_transport.h"

#include "core/object/class_registry.h"

void initialize_network_session_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_ABSTRACT_CLASS(NetworkTransport);
	ORBLIT_REGISTER_CLASS(ENetTransport);
	ORBLIT_REGISTER_CLASS(WebSocketTransport);
	ORBLIT_REGISTER_CLASS(NetworkSession);
}

void uninitialize_network_session_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}

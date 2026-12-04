/**************************************************************************/
/*  enet_register.cpp                                                     */

#include "enet_register.h"

#include "enet_connection.h"
#include "enet_multiplayer_peer.h"
#include "enet_packet_peer.h"

#include "core/error/error_macros.h"
#include "core/object/class_registry.h"

static bool enet_ok = false;

void initialize_enet_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	if (enet_initialize() != 0) {
		PRINT_ERROR("ENet initialization failure");
	} else {
		enet_ok = true;
	}

	ORBLIT_REGISTER_CLASS(ENetMultiplayerPeer);
	ORBLIT_REGISTER_ABSTRACT_CLASS(ENetPacketPeer);
	ORBLIT_REGISTER_CLASS(ENetConnection);
}

void uninitialize_enet_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	if (enet_ok) {
		enet_deinitialize();
	}
}

/**************************************************************************/
/*  photon_register.cpp                                                   */

#include "photon_register.h"

#include "photon_multiplayer_peer.h"

#include "core/config/project_settings.h"
#include "core/object/class_registry.h"

void initialize_photon_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	DEFINE_PROJECT_SETTING_BASIC("network/photon/app_id", "");
	DEFINE_PROJECT_SETTING_BASIC("network/photon/app_version", "1.0");
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING, "network/photon/library", PROPERTY_HINT_FILE, "*.dll,*.dylib,*.so"), "");
	ORBLIT_REGISTER_CLASS(PhotonMultiplayerPeer);
}

void uninitialize_photon_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}

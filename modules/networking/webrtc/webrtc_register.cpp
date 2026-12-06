/**************************************************************************/
/*  webrtc_register.cpp                                                   */

#include "webrtc_register.h"

#include "webrtc_data_channel.h"
#include "webrtc_data_channel_extension.h"
#include "webrtc_multiplayer_peer.h"
#include "webrtc_peer_connection.h"
#include "webrtc_peer_connection_extension.h"

#include "core/config/project_settings.h"
#include "core/object/class_registry.h"

void initialize_webrtc_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "network/limits/webrtc/max_channel_in_buffer_kb", PROPERTY_HINT_RANGE, "2,4096,1,or_greater"), 64);

	ClassRegistry::register_custom_instance_class<WebRTCPeerConnection>();
	ORBLIT_REGISTER_CLASS(WebRTCPeerConnectionExtension);

	ORBLIT_REGISTER_ABSTRACT_CLASS(WebRTCDataChannel);
	ORBLIT_REGISTER_VIRTUAL_CLASS(WebRTCDataChannelExtension);

	ORBLIT_REGISTER_CLASS(WebRTCMultiplayerPeer);
}

void uninitialize_webrtc_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}

/**************************************************************************/
/*  photon_register.cpp                                                   */

#include "photon_register.h"

#include "photon_multiplayer_peer.h"

#include "core/config/project_settings.h"
#include "core/object/class_registry.h"

#ifdef TOOLS_ENABLED
#include "editor/editor_node.h"
#include "editor/export/editor_export.h"
#include "editor/photon_export_plugin.h"

static void add_photon_export_plugin() {
	Ref<PhotonExportPlugin> plugin;
	plugin.instantiate();
	EditorExport::get_singleton()->add_export_plugin(plugin);
}
#endif

void initialize_photon_module(ModuleInitializationLevel in_level) {
#ifdef TOOLS_ENABLED
	if (in_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		EditorNode::add_init_callback(&add_photon_export_plugin);
	}
#endif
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

/**************************************************************************/
/*  photon_export_plugin.cpp                                              */

#include "photon_export_plugin.h"

void PhotonExportPlugin::_export_begin(const HashSet<String> &in_features, bool in_debug, const String &in_path, int in_flags_arg) {
	// The preset knows its feature tags, so each platform can name its own library.
	const String library = get_export_preset()->get_project_setting("network/photon/library");
	if (in_features.has("pc") && !library.is_empty()) {
		add_shared_object(library, Vector<String>());
	}
}

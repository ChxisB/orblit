/**************************************************************************/
/*  photon_export_plugin.h                                                */

#pragma once

#include "editor/export/editor_export_plugin.h"

// Puts the Photon library next to an exported desktop game, where the game looks for it.
class PhotonExportPlugin final : public EditorExportPlugin {
	ORBLIT_CLASS(PhotonExportPlugin, EditorExportPlugin);

protected:
	void _export_begin(const HashSet<String> &in_features, bool in_debug, const String &in_path, int in_flags_arg) override;

public:
	String get_name() const override { return "Photon"; }
};

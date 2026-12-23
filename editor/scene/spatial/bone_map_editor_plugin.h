/**************************************************************************/
/*  bone_map_editor_plugin.h                                              */

#pragma once

#include "editor/plugins/editor_plugin.h"

// Adds the bone mapping editor to the inspector and the skeleton retargeting
// steps to scene import.
class BoneMapEditorPlugin final : public EditorPlugin {
	ORBLIT_CLASS(BoneMapEditorPlugin, EditorPlugin);

public:
	String get_plugin_name() const override { return "BoneMap"; }
	BoneMapEditorPlugin();
};

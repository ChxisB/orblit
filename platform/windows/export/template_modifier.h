/**************************************************************************/
/*  template_modifier.h                                                   */

#pragma once

#include "pe_icon_group.h"
#include "pe_version_info.h"

#include "core/io/file_access.h"

class EditorExportPreset;

// Puts the icon, version information and manifest of a preset into a Windows export template.
class TemplateModifier {
	static Vector<PeVersionString> version_strings(const Ref<EditorExportPreset> &in_preset);
	static PeIconSet load_icons(const String &in_icon_path);

public:
	static Error modify(const Ref<EditorExportPreset> &in_preset, const String &in_template_path, const String &in_icon_path);
};

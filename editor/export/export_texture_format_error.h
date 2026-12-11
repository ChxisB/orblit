/**************************************************************************/
/*  export_texture_format_error.h                                         */

#pragma once

#include "scene/ui/box_container.h"

class Label;

// Warns that the platform needs a texture format the project does not import,
// and links to the setting that turns it on.
class ProjectExportTextureFormatError : public HBoxContainer {
	ORBLIT_CLASS(ProjectExportTextureFormatError, HBoxContainer);

	Label *message = nullptr;
	String setting_identifier;

	void _show_project_setting();

protected:
	void _notification(int in_what);

public:
	void show_for_texture_format(const String &in_friendly_name, const String &in_setting_identifier);

	ProjectExportTextureFormatError();
};

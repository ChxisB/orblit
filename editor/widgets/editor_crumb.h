/**************************************************************************/
/*  editor_crumb.h                                                        */

#pragma once

#include "scene/ui/box_container.h"

class Label;

// The header names where the user is: the project, the open scene after a
// slash, and a dot while that scene has changes that are not saved.
class EditorCrumb : public HBoxContainer {
	ORBLIT_CLASS(EditorCrumb, HBoxContainer);

	Label *project = nullptr;
	Label *scene = nullptr;
	Label *unsaved = nullptr;

public:
	void set_location(const String &in_project, const String &in_scene_file, bool in_unsaved);
	String get_text() const;
	bool is_unsaved_shown() const;

	EditorCrumb();
};

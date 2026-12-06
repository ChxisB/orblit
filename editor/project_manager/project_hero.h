/**************************************************************************/
/*  project_hero.h                                                        */

#pragma once

#include "scene/ui/panel_container.h"

class Button;
class Label;
class Texture2D;
class TextureRect;

// The most recently edited project, shown large above the grid.
class ProjectHero final : public PanelContainer {
	ORBLIT_CLASS(ProjectHero, PanelContainer);

	TextureRect *icon = nullptr;
	Label *title = nullptr;
	Label *path = nullptr;
	Label *edited = nullptr;
	Button *open_button = nullptr;
	Button *menu_button = nullptr;

	void _open_pressed();
	void _menu_pressed();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void show_project(const String &in_title, const String &in_path, const String &in_edited);
	void set_project_icon(const Ref<Texture2D> &in_icon);
	void grab_open_focus();

	ProjectHero();
};

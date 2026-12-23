/**************************************************************************/
/*  filesystem_breadcrumbs.h                                              */

#pragma once

#include "scene/ui/panel_container.h"

class HBoxContainer;
class LineEdit;
class ScrollContainer;

// The folder on show, named from the project down. A press on a name goes there, and a press on
// the space beside the names turns the row into a field to type a path into.
class FileSystemBreadcrumbs final : public PanelContainer {
	ORBLIT_CLASS(FileSystemBreadcrumbs, PanelContainer);

	ScrollContainer *scroll = nullptr;
	HBoxContainer *crumbs = nullptr;
	LineEdit *path_edit = nullptr;
	String folder = "res://";

	void _add_crumb(const String &in_text, const String &in_path);
	void _rebuild();
	void _show_end();
	void _crumb_pressed(const String &in_path);
	void _path_submitted(const String &in_text);
	void _editing_toggled(bool in_editing);
	void _stop_typing();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	[[nodiscard]] static String get_shown_path(const String &in_path);
	[[nodiscard]] static String get_real_path(const String &in_typed);
	[[nodiscard]] static String get_project_label();

	virtual void gui_input(const Ref<InputEvent> &in_event) override;

	void set_folder(const String &in_folder);
	void start_typing();

	FileSystemBreadcrumbs();
};

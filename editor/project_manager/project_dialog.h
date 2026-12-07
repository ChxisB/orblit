/**************************************************************************/
/*  project_dialog.h                                                      */

#pragma once

#include "scene/ui/dialogs.h"

class ProjectForm;

// The pop-up for the small jobs on a project: import, install, rename and duplicate.
// Making a new project has a page of its own.
class ProjectDialog : public ConfirmationDialog {
	ORBLIT_CLASS(ProjectDialog, ConfirmationDialog);

	ProjectForm *form = nullptr;

	void _update_ok_button();
	void _focus_ok_button();

	void ok_pressed() override;

public:
	ProjectForm *get_form() const;

	void ask_for_path_and_show();
	void show_dialog(bool in_reset_name = true);

	ProjectDialog();
};

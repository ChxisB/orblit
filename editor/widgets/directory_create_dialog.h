/**************************************************************************/
/*  directory_create_dialog.h                                             */

#pragma once

#include "scene/ui/dialogs.h"

class EditorValidationPanel;
class Label;
class LineEdit;

class DirectoryCreateDialog : public ConfirmationDialog {
	ORBLIT_CLASS(DirectoryCreateDialog, ConfirmationDialog);

public:
	enum Mode {
		MODE_FILE,
		MODE_DIRECTORY,
	};

private:
	String base_dir;
	Callable accept_callback;
	int mode = MODE_FILE;

	Label *base_path_label = nullptr;
	LineEdit *dir_path = nullptr;
	EditorValidationPanel *validation_panel = nullptr;

	String _sanitize_input(const String &in_input) const;
	String _validate_path(const String &in_path) const;
	void _on_dir_path_changed();

protected:
	virtual void ok_pressed() override;
	virtual void _post_popup() override;

public:
	void config(const String &in_base_dir, const Callable &in_accept_callback, int in_mode, const String &in_title, const String &in_default_name = "");

	DirectoryCreateDialog();
};

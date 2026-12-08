/**************************************************************************/
/*  project_clone.h                                                       */

#pragma once

#include "core/os/thread.h"
#include "scene/ui/dialogs.h"

class Button;
class EditorFileDialog;
class Label;
class LineEdit;

// Copies a project from a Git address into a folder, then tells the project manager where it landed.
class ProjectClone final : public ConfirmationDialog {
	ORBLIT_CLASS(ProjectClone, ConfirmationDialog);
	friend class TestProjectCloneAccessor;

	LineEdit *url = nullptr;
	LineEdit *folder = nullptr;
	Label *message = nullptr;
	EditorFileDialog *file_dialog = nullptr;

	Thread thread;
	String clone_url;
	String target;
	String git_output;
	int exit_code = 0;
	bool cloning = false;
	bool abandoned = false;

	void _update();
	void _browse();
	void _folder_chosen(const String &p_dir);
	static void _clone_thread(void *p_self);
	void _finished();
	void _set_message(const String &p_text, bool p_error);

	void ok_pressed() override;
	void cancel_pressed() override;

protected:
	static void register_members();

public:
	// The last path segment of a Git address without ".git", or an empty string.
	static String name_from_url(const String &p_url);
	static bool is_valid_url(const String &p_url);
	static List<String> make_args(const String &p_url, const String &p_target);

	void show_dialog();

	~ProjectClone();
	ProjectClone();
};

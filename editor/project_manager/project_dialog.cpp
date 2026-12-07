/**************************************************************************/
/*  project_dialog.cpp                                                    */

#include "project_dialog.h"

#include "core/object/callable_mp.h"
#include "editor/project_manager/project_form.h"
#include "editor/themes/editor_scale.h"

void ProjectDialog::_update_ok_button() {
	get_ok_button()->set_disabled(!form->is_ready());
}

void ProjectDialog::_focus_ok_button() {
	get_ok_button()->grab_focus();
}

void ProjectDialog::ok_pressed() {
	form->next();
}

ProjectForm *ProjectDialog::get_form() const {
	return form;
}

void ProjectDialog::ask_for_path_and_show() {
	form->ask_for_path();
}

void ProjectDialog::show_dialog(bool in_reset_name) {
	form->prepare(in_reset_name);
	set_title(form->get_dialog_title());
	set_ok_button_text(form->get_action_text());
	popup_centered(Size2(500, 0) * EDSCALE);
}

ProjectDialog::ProjectDialog() {
	set_hide_on_ok(false);

	form = heap_new(ProjectForm);
	add_child(form);

	form->connect("changed", member_callable(this, &ProjectDialog::_update_ok_button));
	form->connect("action_focus_requested", member_callable(this, &ProjectDialog::_focus_ok_button));
	// The window hides while a file is picked, and comes back with the same fields.
	form->connect("finished", member_callable((Window *)this, &Window::hide));
	form->connect("browse_started", member_callable((Window *)this, &Window::hide));
	form->connect("browse_finished", member_callable(this, &ProjectDialog::show_dialog).bind(false));
}

/**************************************************************************/
/*  vcs_ref_dialogs.cpp                                                   */

#include "vcs_ref_dialogs.h"

#include "core/object/callable_mp.h"
#include "editor/version_control/vcs_widgets.h"
#include "scene/scene_string_names.h"

VCSCreateDialog::VCSCreateDialog(const String &in_title) {
	set_title(in_title);
	set_min_size(Size2(400, 100));
	set_hide_on_ok(true);
	get_ok_button()->set_text(TTR("Create"));
	get_ok_button()->set_disabled(true);

	fields = heap_new(VBoxContainer);
	fields->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	add_child(fields);
}

LineEdit *VCSCreateDialog::add_field(const String &in_caption) {
	LineEdit *field = vcs_widgets::add_field(fields, in_caption);
	field->connect(SCENE_NAME(text_changed), member_callable(this, &VCSCreateDialog::_update_ok_button));
	return field;
}

void VCSCreateDialog::_update_ok_button(const String &in_text) {
	get_ok_button()->set_disabled(in_text.strip_edges().is_empty());
}

VCSRemoveDialog::VCSRemoveDialog(const String &in_title) {
	set_flag(Window::FLAG_RESIZE_DISABLED, true);
	set_title(in_title);
	add_cancel_button();
	get_ok_button()->set_text(TTR("Remove"));
}

void VCSRemoveDialog::ask(const String &in_question) {
	set_text(in_question);
	popup_centered();
}

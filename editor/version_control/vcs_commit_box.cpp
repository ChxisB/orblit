/**************************************************************************/
/*  vcs_commit_box.cpp                                                    */

#include "vcs_commit_box.h"

#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/settings/editor_settings.h"
#include "editor/version_control/vcs_widgets.h"
#include "scene/scene_string_names.h"

VCSCommitBox::VCSCommitBox() {
	vcs_widgets::add_caption(this, TTR("Commit Message"));

	message = heap_new(TextEdit);
	message->set_accessibility_name(TTRC("Commit Message"));
	message->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	message->set_h_grow_direction(Control::GROW_DIRECTION_BEGIN);
	message->set_v_grow_direction(Control::GROW_DIRECTION_END);
	message->set_custom_minimum_size(Size2(200, 100));
	message->set_line_wrapping_mode(TextEdit::LINE_WRAPPING_BOUNDARY);
	message->connect(SCENE_NAME(text_changed), member_callable(this, &VCSCommitBox::_update_button));
	add_child(message);

	ED_SHORTCUT("version_control/commit", TTRC("Commit"), KeyModifierMask::CMD_OR_CTRL | Key::ENTER);

	_build_button_row();
}

void VCSCommitBox::_build_button_row() {
	HBoxContainer *row = heap_new(HBoxContainer);
	add_child(row);

	commit_button = heap_new(Button);
	commit_button->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	commit_button->set_text(TTR("Commit Changes"));
	commit_button->set_disabled(true);
	row->add_child(commit_button);

	amend_toggle = heap_new(CheckButton);
	amend_toggle->set_text(TTR("Amend"));
	amend_toggle->set_pressed_no_signal(false);
	amend_toggle->connect(SCENE_NAME(toggled), member_callable(this, &VCSCommitBox::_toggle_amend));
	row->add_child(amend_toggle);
}

void VCSCommitBox::_update_button() {
	commit_button->set_disabled(stripped_message().is_empty());
	commit_button->set_text(is_amending() ? TTR("Amend Commit Changes") : TTR("Commit Changes"));
}

void VCSCommitBox::_toggle_amend(bool in_toggled) {
	if (in_toggled) {
		draft_message = message->get_text();
		message->set_text(amend_message);
	} else {
		message->set_text(draft_message);
		draft_message = "";
	}
	_update_button();
}

String VCSCommitBox::stripped_message() const {
	return message->get_text().strip_edges();
}

bool VCSCommitBox::is_amending() const {
	return amend_toggle->is_pressed();
}

bool VCSCommitBox::is_submit_shortcut(const Ref<InputEvent> &in_event) const {
	if (!message->has_focus() || stripped_message().is_empty()) {
		return false;
	}
	const Ref<InputEventKey> key = in_event;
	return key.is_valid() && key->is_pressed() && ED_IS_SHORTCUT("version_control/commit", in_event);
}

void VCSCommitBox::accept_message_event() {
	message->accept_event();
}

void VCSCommitBox::reset() {
	message->release_focus();
	commit_button->release_focus();
	amend_toggle->set_pressed_no_signal(false);
	message->set_text("");
	draft_message = "";
}

void VCSCommitBox::offer_amend(const EditorVCSInterface::Commit *in_latest) {
	amend_toggle->set_disabled(!in_latest);
	amend_message = in_latest ? in_latest->msg : String();
	if (in_latest && is_amending()) {
		message->set_text(amend_message);
	}
}

void VCSCommitBox::set_amend_allowed(bool in_allowed) {
	amend_toggle->set_visible(in_allowed);
}

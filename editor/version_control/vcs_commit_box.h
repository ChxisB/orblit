/**************************************************************************/
/*  vcs_commit_box.h                                                      */

#pragma once

#include "core/input/input_event.h"
#include "editor/version_control/editor_vcs_interface.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/check_button.h"
#include "scene/ui/text_edit.h"

// The commit message, the commit button and the switch that amends the latest
// commit instead of making a new one.
class VCSCommitBox final : public VBoxContainer {
	ORBLIT_CLASS(VCSCommitBox, VBoxContainer)

	TextEdit *message = nullptr;
	Button *commit_button = nullptr;
	CheckButton *amend_toggle = nullptr;

	// What the box fills in while amending, and what it gives back afterwards.
	String amend_message;
	String draft_message;

	void _build_button_row();
	void _update_button();
	void _toggle_amend(bool in_toggled);

public:
	[[nodiscard]] TextEdit *message_edit() const { return message; }
	[[nodiscard]] Button *button() const { return commit_button; }

	[[nodiscard]] String stripped_message() const;
	[[nodiscard]] bool is_amending() const;
	// True when the event is the commit shortcut and there is something to commit.
	[[nodiscard]] bool is_submit_shortcut(const Ref<InputEvent> &in_event) const;

	void accept_message_event();
	void reset();
	// Pass the latest commit, or null when there is none to amend.
	void offer_amend(const EditorVCSInterface::Commit *in_latest);
	void set_amend_allowed(bool in_allowed);

	VCSCommitBox();
};

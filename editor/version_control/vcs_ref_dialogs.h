/**************************************************************************/
/*  vcs_ref_dialogs.h                                                     */

#pragma once

#include "scene/ui/box_container.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/line_edit.h"

// Asks for the details of a new branch or remote.
class VCSCreateDialog final : public AcceptDialog {
	ORBLIT_CLASS(VCSCreateDialog, AcceptDialog)

	VBoxContainer *fields = nullptr;

	void _update_ok_button(const String &in_text);

public:
	// The ok button follows whichever field was typed in last.
	LineEdit *add_field(const String &in_caption);

	explicit VCSCreateDialog(const String &in_title);
};

// Asks before a branch or remote is removed.
class VCSRemoveDialog final : public AcceptDialog {
	ORBLIT_CLASS(VCSRemoveDialog, AcceptDialog)

public:
	void ask(const String &in_question);

	explicit VCSRemoveDialog(const String &in_title);
};

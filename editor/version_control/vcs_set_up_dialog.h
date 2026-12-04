/**************************************************************************/
/*  vcs_set_up_dialog.h                                                   */

#pragma once

#include "editor/version_control/vcs_rules.h"
#include "scene/ui/check_button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/file_dialog.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/option_button.h"

// The Local Settings dialog: which version control plugin to use, and the login
// for its remotes.
class VCSSetUpDialog final : public AcceptDialog {
	ORBLIT_CLASS(VCSSetUpDialog, AcceptDialog)

	OptionButton *provider_select = nullptr;
	CheckButton *connect_toggle = nullptr;
	LineEdit *username = nullptr;
	LineEdit *password = nullptr;
	LineEdit *public_key_path = nullptr;
	LineEdit *private_key_path = nullptr;
	LineEdit *passphrase = nullptr;
	Label *warning = nullptr;
	LocalVector<Button *> browse_buttons;

	void _build_provider_rows(Entity *in_parent);
	void _build_login(Entity *in_parent);

	// What one SSH key row calls itself and where it keeps its path.
	struct KeyRow {
		String caption;
		String setting;
		String field_name;
		String browse_tooltip;
		// The screen reader name of the browse button, if it has its own.
		String browse_name;
	};

	// Returns the line that holds the chosen path.
	LineEdit *_add_key_row(Entity *in_parent, const KeyRow &in_row);
	void _browse(Object *in_picker);
	void _update_warning();

public:
	[[nodiscard]] CheckButton *connection_toggle() const { return connect_toggle; }
	[[nodiscard]] String selected_provider() const;
	[[nodiscard]] vcs_rules::Credentials credentials() const;

	void set_providers(const List<StringName> &in_names);
	void set_vcs_active(bool in_active);
	void refresh_icons();

	VCSSetUpDialog();
};

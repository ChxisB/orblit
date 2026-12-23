/**************************************************************************/
/*  vcs_ref_bar.h                                                         */

#pragma once

#include "editor/version_control/vcs_ref_dialogs.h"
#include "scene/ui/button.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/popup_menu.h"

// What the bar asks its owner to do. The comment names what each one is sent.
struct VCSRefBarActions {
	Callable branch_picked; // Item index.
	Callable option_picked; // VCSRefBar::ExtraOption.
	Callable branch_removal_picked; // Item index.
	Callable remote_removal_picked; // Item index.
	Callable refresh_branches;
	Callable refresh_remotes;
	Callable fetch;
	Callable pull;
	Callable push;
	Callable create_branch;
	Callable create_remote;
	Callable remove_branch;
	Callable remove_remote;
};

// The branch and remote pickers, the network buttons, a menu of rarer actions
// and the dialogs those open.
class VCSRefBar final : public HFlowContainer {
	ORBLIT_CLASS(VCSRefBar, HFlowContainer)

public:
	enum ExtraOption {
		EXTRA_OPTION_FORCE_PUSH,
		EXTRA_OPTION_CREATE_BRANCH,
		EXTRA_OPTION_CREATE_REMOTE,
	};

private:
	OptionButton *branch_select = nullptr;
	OptionButton *remote_select = nullptr;
	Button *fetch_button = nullptr;
	Button *pull_button = nullptr;
	Button *push_button = nullptr;
	MenuButton *extra_options = nullptr;
	PopupMenu *branch_removals = nullptr;
	PopupMenu *remote_removals = nullptr;

	VCSCreateDialog *branch_form = nullptr;
	LineEdit *branch_name_field = nullptr;
	VCSRemoveDialog *branch_removal = nullptr;
	VCSCreateDialog *remote_form = nullptr;
	LineEdit *remote_name_field = nullptr;
	LineEdit *remote_url_field = nullptr;
	VCSRemoveDialog *remote_removal = nullptr;

	OptionButton *_add_ref_select(const String &in_tooltip);
	Button *_add_flat_button(const String &in_tooltip);
	void _build_dialogs();
	void _build_extra_options();
	void _update_removal_lists();

public:
	void connect_actions(const VCSRefBarActions &in_actions);
	void refresh_icons();

	// The current one stays selected.
	void set_branches(const List<String> &in_names, const String &in_current);
	void set_remotes(const List<String> &in_names);

	[[nodiscard]] String selected_remote() const;
	[[nodiscard]] String branch_name(int in_index) const;
	// The names as listed under "Remove Branch" and "Remove Remote".
	[[nodiscard]] String removable_branch(int in_index) const;
	[[nodiscard]] String removable_remote(int in_index) const;

	[[nodiscard]] String new_branch_name() const;
	[[nodiscard]] String new_remote_name() const;
	[[nodiscard]] String new_remote_url() const;
	void clear_branch_form();
	void clear_remote_form();

	void ask_new_branch();
	void ask_new_remote();
	void ask_remove_branch(const String &in_question);
	void ask_remove_remote(const String &in_question);

	VCSRefBar();
};

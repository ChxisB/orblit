/**************************************************************************/
/*  version_control_editor_plugin.h                                       */

#pragma once

#include "editor/plugins/editor_plugin.h"
#include "editor/version_control/editor_vcs_interface.h"
#include "editor/version_control/vcs_change_style.h"
#include "scene/ui/popup_menu.h"

class AcceptDialog;
class Control;
class EditorDock;
class Tree;
class TreeItem;
class VBoxContainer;
class VCSChangeList;
class VCSCommitBox;
class VCSDiffView;
class VCSHistoryList;
class VCSMetadataDialog;
class VCSRefBar;
class VCSSetUpDialog;

// Puts the version control plugin of a project on screen: the Commit dock, the
// diff dock and the settings dialogs.
class VersionControlEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(VersionControlEditorPlugin, EditorPlugin)

	static VersionControlEditorPlugin *singleton;

	List<StringName> available_plugins;
	PopupMenu *version_control_actions = nullptr;

	VCSMetadataDialog *metadata_dialog = nullptr;
	VCSSetUpDialog *set_up_dialog = nullptr;
	AcceptDialog *discard_all_confirm = nullptr;

	EditorDock *version_commit_dock = nullptr;
	VCSChangeList *unstaged = nullptr;
	VCSChangeList *staged = nullptr;
	VCSCommitBox *commit_box = nullptr;
	VCSHistoryList *history = nullptr;
	VCSRefBar *ref_bar = nullptr;

	EditorDock *version_control_dock = nullptr;
	VCSDiffView *diff_view = nullptr;

	VCSChangeStyle change_style;
	// Held between asking for a removal and the answer.
	String branch_to_remove;
	String remote_to_remove;

	void _notification(int in_what);

	void _build_dialogs();
	void _build_commit_dock();
	void _build_change_lists(VBoxContainer *in_column);
	void _build_discard_confirm(VBoxContainer *in_column);
	void _connect_ref_bar();
	void _build_version_control_dock();

	void _initialize_vcs();
	bool _load_plugin(const String &in_name_arg);
	void _toggle_vcs_integration(bool in_toggled);
	void _set_credentials();
	void _create_vcs_metadata_files();
	void _update_theme();

	void _refresh_all();
	void _refresh_stage_area();
	void _refresh_commit_list();
	void _refresh_branch_list();
	void _refresh_remote_list();
	void _update_opened_tabs();

	void _move_item(const Tree *in_tree_arg, const TreeItem *in_item);
	void _move_all(Object *in_tree_arg);
	void _item_activated(Object *in_tree_arg);
	void _cell_button_pressed(Object *in_item, int in_column, int in_id_arg, int in_mouse_button_index);
	void _open_file(const String &in_file_path);
	void _discard_file(const String &in_file_path, EditorVCSInterface::ChangeType in_change);
	void _confirm_discard_all();
	void _discard_all();
	void _load_diff(Object *in_tree_arg);
	void _commit();
	void _commit_message_gui_input(const Ref<InputEvent> &in_event);

	void _branch_item_selected(int in_index);
	void _extra_option_selected(int in_option);
	void _fetch();
	void _pull();
	void _push();
	void _force_push();
	void _create_branch();
	void _create_remote();
	void _popup_branch_remove_confirm(int in_index);
	void _popup_remote_remove_confirm(int in_index);
	void _remove_branch();
	void _remove_remote();

public:
	static VersionControlEditorPlugin *get_singleton();

	void popup_vcs_metadata_dialog();
	void popup_vcs_set_up_dialog(const Control *in_gui_base);

	PopupMenu *get_version_control_actions_panel() const { return version_control_actions; }

	void register_editor();
	void fetch_available_vcs_plugin_names();
	void shut_down();

	VersionControlEditorPlugin();
	~VersionControlEditorPlugin();
};

/**************************************************************************/
/*  version_control_editor_plugin.cpp                                     */

#include "version_control_editor_plugin.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "editor/docks/editor_dock.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/version_control/vcs_change_list.h"
#include "editor/version_control/vcs_commit_box.h"
#include "editor/version_control/vcs_diff_view.h"
#include "editor/version_control/vcs_history_list.h"
#include "editor/version_control/vcs_metadata_dialog.h"
#include "editor/version_control/vcs_ref_bar.h"
#include "editor/version_control/vcs_set_up_dialog.h"
#include "scene/scene_string_names.h"
#include "scene/ui/separator.h"

// Every command needs a plugin, and there is none until one has been loaded.
#define RETURN_WITHOUT_PLUGIN() \
	RETURN_IF_NULL_MSG(EditorVCSInterface::get_singleton(), "No VCS plugin is initialized. Select a Version Control Plugin from Project menu.")

static EditorVCSInterface *vcs_plugin_in_use() {
	return EditorVCSInterface::get_singleton();
}

VersionControlEditorPlugin *VersionControlEditorPlugin::singleton = nullptr;

VersionControlEditorPlugin *VersionControlEditorPlugin::get_singleton() {
	return singleton ? singleton : heap_new(VersionControlEditorPlugin);
}

VersionControlEditorPlugin::VersionControlEditorPlugin() {
	singleton = this;

	version_control_actions = heap_new(PopupMenu);
	_build_dialogs();
	_build_commit_dock();
	_build_version_control_dock();
	EditorNode::get_singleton()->get_gui_base()->connect(SCENE_NAME(theme_changed), member_callable(this, &VersionControlEditorPlugin::_update_theme));
}

VersionControlEditorPlugin::~VersionControlEditorPlugin() {
	shut_down();
	heap_delete(version_commit_dock);
	heap_delete(version_control_dock);
	heap_delete(version_control_actions);
}

void VersionControlEditorPlugin::_build_dialogs() {
	Control *base = EditorInterface::get_singleton()->get_base_control();

	metadata_dialog = heap_new(VCSMetadataDialog);
	metadata_dialog->get_ok_button()->connect(SCENE_NAME(pressed), member_callable(this, &VersionControlEditorPlugin::_create_vcs_metadata_files));
	base->add_child(metadata_dialog);

	set_up_dialog = heap_new(VCSSetUpDialog);
	base->add_child(set_up_dialog);
	set_up_dialog->get_ok_button()->connect(SCENE_NAME(pressed), member_callable(this, &VersionControlEditorPlugin::_set_credentials));
	set_up_dialog->connection_toggle()->connect(SCENE_NAME(toggled), member_callable(this, &VersionControlEditorPlugin::_toggle_vcs_integration));
}

void VersionControlEditorPlugin::_build_commit_dock() {
	version_commit_dock = heap_new(EditorDock);
	version_commit_dock->set_visible(false);
	version_commit_dock->set_name(TTRC("Commit"));
	version_commit_dock->set_layout_key("VersionCommit");
	version_commit_dock->set_icon_name("VCSCommit");
	version_commit_dock->set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("docks/open_version_control", TTRC("Open Version Control Dock")));
	version_commit_dock->set_default_slot(EditorDock::DOCK_SLOT_RIGHT_UL);

	VBoxContainer *column = heap_new(VBoxContainer);
	version_commit_dock->add_child(column);
	_build_change_lists(column);

	commit_box = heap_new(VCSCommitBox);
	column->add_child(commit_box);
	commit_box->message_edit()->connect(SCENE_NAME(gui_input), member_callable(this, &VersionControlEditorPlugin::_commit_message_gui_input));
	commit_box->button()->connect(SCENE_NAME(pressed), member_callable(this, &VersionControlEditorPlugin::_commit));

	column->add_child(heap_new(HSeparator));

	history = heap_new(VCSHistoryList);
	column->add_child(history);
	history->page_size_select()->connect(SCENE_NAME(item_selected), member_callable(this, &VersionControlEditorPlugin::_refresh_commit_list).unbind(1));
	history->commits()->connect(SCENE_NAME(item_selected), member_callable(this, &VersionControlEditorPlugin::_load_diff).bind(history->commits()));

	ref_bar = heap_new(VCSRefBar);
	column->add_child(ref_bar);
	_connect_ref_bar();
}

void VersionControlEditorPlugin::_build_change_lists(VBoxContainer *in_column) {
	unstaged = heap_new(VCSChangeList(TTR("Unstaged Changes")));
	in_column->add_child(unstaged);
	Button *refresh = unstaged->add_header_button("Reload", TTR("Detect new changes"));
	refresh->connect(SCENE_NAME(pressed), member_callable(this, &VersionControlEditorPlugin::_refresh_all));

	_build_discard_confirm(in_column);
	Button *discard_all = unstaged->add_header_button("Close", TTR("Discard all changes"));
	discard_all->connect(SCENE_NAME(pressed), member_callable(this, &VersionControlEditorPlugin::_confirm_discard_all));

	Button *stage_all = unstaged->add_header_button("MoveDown", TTR("Stage all changes"));
	stage_all->set_accessibility_name(TTRC("Stage all changes"));
	stage_all->connect(SCENE_NAME(pressed), member_callable(this, &VersionControlEditorPlugin::_move_all).bind(unstaged->files()));

	staged = heap_new(VCSChangeList(TTR("Staged Changes")));
	in_column->add_child(staged);
	Button *unstage_all = staged->add_header_button("MoveUp", TTR("Unstage all changes"));
	unstage_all->set_accessibility_name(TTRC("Unstage all changes"));
	unstage_all->connect(SCENE_NAME(pressed), member_callable(this, &VersionControlEditorPlugin::_move_all).bind(staged->files()));

	for (VCSChangeList *list : { unstaged, staged }) {
		list->add_row_button("File", VCSChangeList::BUTTON_TYPE_OPEN, TTR("Open in editor"));
		Tree *tree = list->files();
		tree->connect(SCENE_NAME(item_selected), member_callable(this, &VersionControlEditorPlugin::_load_diff).bind(tree));
		tree->connect(CACHED_NAME("item_activated"), member_callable(this, &VersionControlEditorPlugin::_item_activated).bind(tree));
		tree->connect(CACHED_NAME("button_clicked"), member_callable(this, &VersionControlEditorPlugin::_cell_button_pressed));
	}
	unstaged->add_row_button("Close", VCSChangeList::BUTTON_TYPE_DISCARD, TTR("Discard changes"));
}

void VersionControlEditorPlugin::_build_discard_confirm(VBoxContainer *in_column) {
	discard_all_confirm = heap_new(AcceptDialog);
	discard_all_confirm->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	discard_all_confirm->set_title(TTR("Discard all changes"));
	discard_all_confirm->set_min_size(Size2i(400, 50));
	discard_all_confirm->set_text(TTR("This operation is IRREVERSIBLE. Your changes will be deleted FOREVER."));
	discard_all_confirm->set_hide_on_ok(true);
	discard_all_confirm->set_ok_button_text(TTR("Permanentally delete my changes"));
	discard_all_confirm->add_cancel_button();
	in_column->add_child(discard_all_confirm);
	discard_all_confirm->get_ok_button()->connect(SCENE_NAME(pressed), member_callable(this, &VersionControlEditorPlugin::_discard_all));
}

void VersionControlEditorPlugin::_connect_ref_bar() {
	VCSRefBarActions actions;
	actions.branch_picked = member_callable(this, &VersionControlEditorPlugin::_branch_item_selected);
	actions.option_picked = member_callable(this, &VersionControlEditorPlugin::_extra_option_selected);
	actions.branch_removal_picked = member_callable(this, &VersionControlEditorPlugin::_popup_branch_remove_confirm);
	actions.remote_removal_picked = member_callable(this, &VersionControlEditorPlugin::_popup_remote_remove_confirm);
	actions.refresh_branches = member_callable(this, &VersionControlEditorPlugin::_refresh_branch_list);
	actions.refresh_remotes = member_callable(this, &VersionControlEditorPlugin::_refresh_remote_list);
	actions.fetch = member_callable(this, &VersionControlEditorPlugin::_fetch);
	actions.pull = member_callable(this, &VersionControlEditorPlugin::_pull);
	actions.push = member_callable(this, &VersionControlEditorPlugin::_push);
	actions.create_branch = member_callable(this, &VersionControlEditorPlugin::_create_branch);
	actions.create_remote = member_callable(this, &VersionControlEditorPlugin::_create_remote);
	actions.remove_branch = member_callable(this, &VersionControlEditorPlugin::_remove_branch);
	actions.remove_remote = member_callable(this, &VersionControlEditorPlugin::_remove_remote);
	ref_bar->connect_actions(actions);
}

void VersionControlEditorPlugin::_build_version_control_dock() {
	version_control_dock = heap_new(EditorDock);
	version_control_dock->set_name(TTRC("Version Control"));
	version_control_dock->set_icon_name("VcsBranches");
	version_control_dock->set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_version_control_bottom_panel", TTRC("Toggle Version Control Dock")));
	version_control_dock->set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	version_control_dock->set_available_layouts(EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_FLOATING);
	version_control_dock->set_global(false);
	version_control_dock->set_transient(true);
	version_control_dock->set_closable(true);
	version_control_dock->set_custom_minimum_size(Size2(0, 300) * EDSCALE);
	// The diff dock has nothing to show once the Commit dock is closed.
	version_commit_dock->connect("closed", member_callable(EditorDockManager::get_singleton(), &EditorDockManager::close_dock).bind(version_control_dock));

	diff_view = heap_new(VCSDiffView);
	version_control_dock->add_child(diff_view);
}

void VersionControlEditorPlugin::_notification(int in_what) {
	if (in_what != NOTIFICATION_START) {
		return;
	}
	const String installed_plugin = GET_PROJECT_SETTING("editor/version_control/plugin_name");
	const bool has_autoload_enable = GET_PROJECT_SETTING("editor/version_control/autoload_on_startup");
	if (!installed_plugin.is_empty() && has_autoload_enable && _load_plugin(installed_plugin)) {
		_set_credentials();
	}
}

void VersionControlEditorPlugin::popup_vcs_metadata_dialog() {
	metadata_dialog->popup_centered();
}

void VersionControlEditorPlugin::_create_vcs_metadata_files() {
	String dir = "res://";
	EditorVCSInterface::create_vcs_metadata_files(metadata_dialog->selected_type(), dir);
}

void VersionControlEditorPlugin::popup_vcs_set_up_dialog(const Control *in_gui_base) {
	fetch_available_vcs_plugin_names();
	if (available_plugins.is_empty()) {
		EditorNode::get_singleton()->show_warning(TTR("No VCS plugins are available in the project. Install a VCS plugin to use VCS integration features."), TTR("Error"));
		return;
	}
	const Size2 window_size = in_gui_base->get_viewport_rect().size;
	const Size2 popup_size = Size2(400, 100).min(window_size * 0.5);
	set_up_dialog->set_providers(available_plugins);
	set_up_dialog->popup_centered_clamped(popup_size * EDSCALE);
}

void VersionControlEditorPlugin::fetch_available_vcs_plugin_names() {
	available_plugins.clear();
	ClassRegistry::get_direct_inheriters_from_class(EditorVCSInterface::get_static_class_name(), &available_plugins);
}

void VersionControlEditorPlugin::_toggle_vcs_integration(bool in_toggled) {
	if (in_toggled) {
		_initialize_vcs();
	} else {
		shut_down();
	}
}

void VersionControlEditorPlugin::_initialize_vcs() {
	RETURN_IF_MSG(EditorVCSInterface::get_singleton(), EditorVCSInterface::get_singleton()->get_vcs_name() + " is already active.");

	const String selected_plugin = set_up_dialog->selected_provider();
	if (!_load_plugin(selected_plugin)) {
		return;
	}
	ProjectSettings *settings = ProjectSettings::get_singleton();
	settings->set("editor/version_control/autoload_on_startup", true);
	settings->set("editor/version_control/plugin_name", selected_plugin);
	settings->save();
}

bool VersionControlEditorPlugin::_load_plugin(const String &in_name_arg) {
	Object *extension_instance = ClassRegistry::instantiate(in_name_arg);
	RETURN_VALUE_IF_NULL_MSG(extension_instance, false, "Received a nullptr VCS extension instance during construction.");

	EditorVCSInterface *vcs_plugin = Object::cast_to<EditorVCSInterface>(extension_instance);
	RETURN_VALUE_IF_NULL_MSG(vcs_plugin, false, vformat("Could not cast VCS extension instance to %s.", EditorVCSInterface::get_static_class_name()));

	const String res_dir = OS::get_singleton()->get_resource_dir();
	RETURN_VALUE_IF_MSG(!vcs_plugin->initialize(res_dir), false, "Could not initialize " + in_name_arg);

	EditorVCSInterface::set_singleton(vcs_plugin);

	register_editor();
	EditorFileSystem::get_singleton()->connect(CACHED_NAME("filesystem_changed"), member_callable(this, &VersionControlEditorPlugin::_refresh_stage_area));
	_refresh_all();
	commit_box->set_amend_allowed(vcs_plugin->allow_amends());
	return true;
}

void VersionControlEditorPlugin::register_editor() {
	EditorDockManager::get_singleton()->add_dock(version_commit_dock);
	EditorDockManager::get_singleton()->add_dock(version_control_dock);
	version_control_dock->close();
	set_up_dialog->set_vcs_active(true);
}

void VersionControlEditorPlugin::shut_down() {
	if (!vcs_plugin_in_use()) {
		return;
	}
	const Callable refresh = member_callable(this, &VersionControlEditorPlugin::_refresh_stage_area);
	if (EditorFileSystem::get_singleton()->is_connected(CACHED_NAME("filesystem_changed"), refresh)) {
		EditorFileSystem::get_singleton()->disconnect(CACHED_NAME("filesystem_changed"), refresh);
	}

	vcs_plugin_in_use()->shut_down();
	heap_delete(vcs_plugin_in_use());
	EditorVCSInterface::set_singleton(nullptr);

	EditorDockManager::get_singleton()->remove_dock(version_commit_dock);
	EditorDockManager::get_singleton()->remove_dock(version_control_dock);
	set_up_dialog->set_vcs_active(false);
}

void VersionControlEditorPlugin::_set_credentials() {
	RETURN_WITHOUT_PLUGIN();

	const vcs_rules::Credentials login = set_up_dialog->credentials();
	vcs_plugin_in_use()->set_credentials(login.username, login.password, login.public_key_path, login.private_key_path, login.passphrase);

	// Passwords are never saved.
	EditorSettings *settings = EditorSettings::get_singleton();
	settings->set_setting("version_control/username", login.username);
	settings->set_setting("version_control/ssh_public_key_path", login.public_key_path);
	settings->set_setting("version_control/ssh_private_key_path", login.private_key_path);
}

void VersionControlEditorPlugin::_update_theme() {
	change_style.apply_theme(EditorNode::get_singleton()->get_editor_theme());
	set_up_dialog->refresh_icons();
	unstaged->refresh_icons();
	staged->refresh_icons();
	ref_bar->refresh_icons();

	if (vcs_plugin_in_use()) {
		_refresh_stage_area();
	}
}

void VersionControlEditorPlugin::_refresh_all() {
	_refresh_stage_area();
	_refresh_commit_list();
	_refresh_branch_list();
	_refresh_remote_list();
}

void VersionControlEditorPlugin::_refresh_stage_area() {
	RETURN_WITHOUT_PLUGIN();

	staged->clear_files();
	unstaged->clear_files();
	const List<EditorVCSInterface::StatusFile> changes = vcs_plugin_in_use()->get_modified_files_data();
	for (const EditorVCSInterface::StatusFile &file : changes) {
		if (file.area == EditorVCSInterface::TREE_AREA_STAGED) {
			staged->add_file(file.file_path, file.change_type, change_style);
		} else if (file.area == EditorVCSInterface::TREE_AREA_UNSTAGED) {
			unstaged->add_file(file.file_path, file.change_type, change_style);
		}
	}
	staged->files()->queue_redraw();
	unstaged->files()->queue_redraw();
	version_commit_dock->set_name(vcs_rules::commit_tab_title(changes.size()));
}

void VersionControlEditorPlugin::_refresh_commit_list() {
	RETURN_WITHOUT_PLUGIN();

	history->clear();
	const List<EditorVCSInterface::Commit> commits = vcs_plugin_in_use()->get_previous_commits(history->page_size());
	for (const EditorVCSInterface::Commit &commit : commits) {
		history->add_commit(commit);
	}
	commit_box->offer_amend(commits.is_empty() ? nullptr : &commits.front()->get());
}

void VersionControlEditorPlugin::_refresh_branch_list() {
	RETURN_WITHOUT_PLUGIN();

	const List<String> branches = vcs_plugin_in_use()->get_branch_list();
	ref_bar->set_branches(branches, vcs_plugin_in_use()->get_current_branch_name());
}

void VersionControlEditorPlugin::_refresh_remote_list() {
	RETURN_WITHOUT_PLUGIN();

	ref_bar->set_remotes(vcs_plugin_in_use()->get_remotes());
}

void VersionControlEditorPlugin::_update_opened_tabs() {
	const Vector<EditorData::EditedScene> open_scenes = EditorNode::get_editor_data().get_edited_scenes();
	for (const EditorData::EditedScene &scene : open_scenes) {
		if (scene.root) {
			EditorNode::get_singleton()->reload_scene(scene.path);
		}
	}
}

void VersionControlEditorPlugin::_move_item(const Tree *in_tree_arg, const TreeItem *in_item) {
	RETURN_WITHOUT_PLUGIN();

	if (in_tree_arg == staged->files()) {
		vcs_plugin_in_use()->unstage_file(VCSChangeList::path_of(in_item));
	} else {
		vcs_plugin_in_use()->stage_file(VCSChangeList::path_of(in_item));
	}
}

void VersionControlEditorPlugin::_move_all(Object *in_tree_arg) {
	Tree *tree = Object::cast_to<Tree>(in_tree_arg);
	for (TreeItem *entry = tree->get_root()->get_first_child(); entry; entry = entry->get_next()) {
		_move_item(tree, entry);
	}
	_refresh_stage_area();
}

void VersionControlEditorPlugin::_item_activated(Object *in_tree_arg) {
	Tree *tree = Object::cast_to<Tree>(in_tree_arg);
	_move_item(tree, tree->get_selected());
	_refresh_stage_area();
}

void VersionControlEditorPlugin::_cell_button_pressed(Object *in_item, int in_column, int in_id_arg, int in_mouse_button_index) {
	const TreeItem *item = Object::cast_to<TreeItem>(in_item);
	const String file_path = VCSChangeList::path_of(item);
	const EditorVCSInterface::ChangeType change = VCSChangeList::change_of(item);

	if (in_id_arg == VCSChangeList::BUTTON_TYPE_OPEN && change != EditorVCSInterface::CHANGE_TYPE_DELETED) {
		_open_file(file_path);
	} else if (in_id_arg == VCSChangeList::BUTTON_TYPE_DISCARD) {
		_discard_file(file_path, change);
		_refresh_stage_area();
	}
}

void VersionControlEditorPlugin::_open_file(const String &in_file_path) {
	Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	if (!dir->file_exists(in_file_path)) {
		return;
	}
	const String resource_path = "res://" + in_file_path;
	if (ResourceLoader::get_resource_type(resource_path) == "Prefab") {
		EditorNode::get_singleton()->open_scene(resource_path);
	} else {
		FileSystemDock::get_singleton()->navigate_to_path(resource_path);
	}
}

void VersionControlEditorPlugin::_discard_file(const String &in_file_path, EditorVCSInterface::ChangeType in_change) {
	RETURN_WITHOUT_PLUGIN();

	if (in_change == EditorVCSInterface::CHANGE_TYPE_NEW) {
		// The plugin does not track a new file yet, so delete it here.
		Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_RESOURCES);
		dir->remove(in_file_path);
	} else {
		vcs_plugin_in_use()->discard_file(in_file_path);
	}
	// The editor does not fully pick up a discarded project.orblit from this.
	EditorFileSystem::get_singleton()->update_file(in_file_path);
}

void VersionControlEditorPlugin::_confirm_discard_all() {
	discard_all_confirm->popup_centered();
}

void VersionControlEditorPlugin::_discard_all() {
	for (TreeItem *entry = unstaged->files()->get_root()->get_first_child(); entry; entry = entry->get_next()) {
		_discard_file(VCSChangeList::path_of(entry), VCSChangeList::change_of(entry));
	}
	_refresh_stage_area();
}

void VersionControlEditorPlugin::_load_diff(Object *in_tree_arg) {
	RETURN_WITHOUT_PLUGIN();

	version_control_dock->make_visible();

	const Tree *tree = Object::cast_to<Tree>(in_tree_arg);
	EditorVCSInterface *vcs = vcs_plugin_in_use();
	if (tree == history->commits()) {
		const vcs_rules::CommitHeader header = history->selected_header();
		diff_view->show_commit(history->selected_title(), header, vcs->get_diff(header.id, EditorVCSInterface::TREE_AREA_COMMIT));
		return;
	}
	const String file_path = VCSChangeList::path_of(tree->get_selected());
	if (tree == staged->files()) {
		diff_view->show_changes(TTR("Staged Changes"), vcs->get_diff(file_path, EditorVCSInterface::TREE_AREA_STAGED));
	} else {
		diff_view->show_changes(TTR("Unstaged Changes"), vcs->get_diff(file_path, EditorVCSInterface::TREE_AREA_UNSTAGED));
	}
}

void VersionControlEditorPlugin::_commit() {
	RETURN_WITHOUT_PLUGIN();

	const String msg = commit_box->stripped_message();
	RETURN_IF_MSG(msg.is_empty(), "No commit message was provided.");

	vcs_plugin_in_use()->commit(msg, commit_box->is_amending());

	version_control_dock->close();
	commit_box->reset();

	_refresh_stage_area();
	_refresh_commit_list();
	_refresh_branch_list();
	diff_view->clear();
}

void VersionControlEditorPlugin::_commit_message_gui_input(const Ref<InputEvent> &in_event) {
	if (!commit_box->is_submit_shortcut(in_event)) {
		return;
	}
	// With nothing staged, the shortcut commits every change.
	if (staged->is_empty()) {
		_move_all(unstaged->files());
	}
	_commit();
	commit_box->accept_message_event();
}

void VersionControlEditorPlugin::_branch_item_selected(int in_index) {
	RETURN_WITHOUT_PLUGIN();

	vcs_plugin_in_use()->checkout_branch(ref_bar->branch_name(in_index));

	// The checkout changed files under the editor's feet.
	EditorFileSystem::get_singleton()->scan_changes();
	ScriptEditor::get_singleton()->reload_scripts();

	_refresh_branch_list();
	_refresh_commit_list();
	_refresh_stage_area();
	diff_view->clear();
	_update_opened_tabs();
}

void VersionControlEditorPlugin::_extra_option_selected(int in_option) {
	RETURN_WITHOUT_PLUGIN();

	switch (VCSRefBar::ExtraOption(in_option)) {
		case VCSRefBar::EXTRA_OPTION_FORCE_PUSH:
			_force_push();
			break;
		case VCSRefBar::EXTRA_OPTION_CREATE_BRANCH:
			ref_bar->ask_new_branch();
			break;
		case VCSRefBar::EXTRA_OPTION_CREATE_REMOTE:
			ref_bar->ask_new_remote();
			break;
	}
}

void VersionControlEditorPlugin::_fetch() {
	RETURN_WITHOUT_PLUGIN();

	vcs_plugin_in_use()->fetch(ref_bar->selected_remote());
	_refresh_branch_list();
}

void VersionControlEditorPlugin::_pull() {
	RETURN_WITHOUT_PLUGIN();

	vcs_plugin_in_use()->pull(ref_bar->selected_remote());
	_refresh_stage_area();
	_refresh_branch_list();
	_refresh_commit_list();
	diff_view->clear();
	_update_opened_tabs();
}

void VersionControlEditorPlugin::_push() {
	RETURN_WITHOUT_PLUGIN();

	vcs_plugin_in_use()->push(ref_bar->selected_remote(), false);
}

void VersionControlEditorPlugin::_force_push() {
	RETURN_WITHOUT_PLUGIN();

	vcs_plugin_in_use()->push(ref_bar->selected_remote(), true);
}

void VersionControlEditorPlugin::_create_branch() {
	RETURN_WITHOUT_PLUGIN();

	const String name = ref_bar->new_branch_name();
	vcs_plugin_in_use()->create_branch(name);
	vcs_plugin_in_use()->checkout_branch(name);

	ref_bar->clear_branch_form();
	_refresh_branch_list();
}

void VersionControlEditorPlugin::_create_remote() {
	RETURN_WITHOUT_PLUGIN();

	vcs_plugin_in_use()->create_remote(ref_bar->new_remote_name(), ref_bar->new_remote_url());

	ref_bar->clear_remote_form();
	_refresh_remote_list();
}

void VersionControlEditorPlugin::_popup_branch_remove_confirm(int in_index) {
	branch_to_remove = ref_bar->removable_branch(in_index);
	ref_bar->ask_remove_branch(vformat(TTR("Do you want to remove the %s branch?"), branch_to_remove));
}

void VersionControlEditorPlugin::_popup_remote_remove_confirm(int in_index) {
	remote_to_remove = ref_bar->removable_remote(in_index);
	// The question names the last branch asked about, not the remote.
	ref_bar->ask_remove_remote(vformat(TTR("Do you want to remove the %s remote?"), branch_to_remove));
}

void VersionControlEditorPlugin::_remove_branch() {
	RETURN_WITHOUT_PLUGIN();

	vcs_plugin_in_use()->remove_branch(branch_to_remove);
	branch_to_remove.clear();
	_refresh_branch_list();
}

void VersionControlEditorPlugin::_remove_remote() {
	RETURN_WITHOUT_PLUGIN();

	vcs_plugin_in_use()->remove_remote(remote_to_remove);
	remote_to_remove.clear();
	_refresh_remote_list();
}

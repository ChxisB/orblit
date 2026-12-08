/**************************************************************************/
/*  project_manager_projects.cpp                                          */

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/version.h"
#include "editor/project_manager/new_project_page.h"
#include "editor/project_manager/project_clone.h"
#include "editor/project_manager/project_dialog.h"
#include "editor/project_manager/project_form.h"
#include "editor/project_manager/project_list.h"
#include "editor/project_manager/project_manager.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/box_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/menu_button.h"
#include "systems/display/display_system.h"

void ProjectManager::_update_list_placeholder() {
	const bool has_projects = project_list->get_project_count() > 0;
	page_heading->set_text(has_projects ? TTRC("Projects") : TTRC("Get started"));
	filter_row->set_visible(has_projects);
	project_list->set_visible(has_projects);
	empty_list_placeholder->set_visible(!has_projects);
}

void ProjectManager::_update_more_menu() {
	PopupMenu *popup = more_button->get_popup();
	popup->set_item_disabled(popup->get_item_index(MORE_REMOVE_MISSING), !project_list->is_any_project_missing());
}

void ProjectManager::_on_more_selected(int in_id) {
	switch (in_id) {
		case MORE_SCAN:
			_scan_projects();
			break;
		case MORE_REMOVE_MISSING:
			_erase_missing_projects();
			break;
		case MORE_ABOUT:
			_show_about();
			break;
	}
}

void ProjectManager::_scan_projects() {
	scan_dir->popup_file_dialog();
}

void ProjectManager::_open_guide() {
	OS::get_singleton()->shell_open(ORBLIT_VERSION_DOCS_URL "/");
}

void ProjectManager::_on_order_option_changed(int in_index) {
	if (is_inside_stage()) {
		project_list->set_order_option(in_index, true);
	}
}

void ProjectManager::_on_search_term_changed(const String &in_term) {
	project_list->set_search_term(in_term);
	project_list->sort_projects();
	// The search box has focus at startup, so Enter alone opens the first match.
	project_list->select_first_visible_project();
}

void ProjectManager::_on_search_term_submitted(const String &in_text) {
	_open_selected_projects_check_recovery_mode();
}

void ProjectManager::_files_dropped(PackedStringArray in_files) {
	// One ZIP installs as a new project. Anything else adds folders.
	if (in_files.size() == 1 && in_files[0].ends_with(".zip")) {
		_install_dropped_zip(in_files[0]);
		return;
	}
	_add_dropped_folders(in_files);
}

#ifdef WEB_ENABLED

// Moves the files of one folder. Returns false once one cannot move.
static bool move_dropped_files(const String &in_from, const String &in_to, PackedStringArray &r_errors) {
	for (const String &name : DirAccess::get_files_at(in_from)) {
		const String source = in_from + "/" + name;
		const String target = in_to + "/" + name;
		if (DirAccess::rename_absolute(source, target) != OK) {
			r_errors.push_back(vformat("Failed to move file: '%s' to '%s'", source, target));
			return false;
		}
	}
	return true;
}

// Web drops land in a temporary folder, so they move to the home folder to last.
static bool move_dropped_folder(const String &in_from_base, const String &in_name, const String &in_home, PackedStringArray &r_errors) {
	List<String> pending;
	pending.push_back(in_name);
	while (pending.size()) {
		const String current = pending.front()->get();
		pending.pop_front();
		if (DirAccess::make_dir_absolute(in_home + "/" + current) != OK) {
			r_errors.push_back(vformat("Failed to create folder: '%s/%s'", in_home, current));
			return false;
		}
		if (!move_dropped_files(in_from_base + "/" + current, in_home + "/" + current, r_errors)) {
			return false;
		}
		for (const String &child : DirAccess::get_directories_at(in_from_base + "/" + current)) {
			pending.push_back(current + "/" + child);
		}
	}
	return true;
}

static void remove_half_moved_folder(const String &in_path) {
	Ref<DirAccess> folder = DirAccess::open(in_path);
	if (folder.is_valid()) {
		folder->erase_contents_recursive();
		folder.unref();
		DirAccess::remove_absolute(in_path);
	}
}

void ProjectManager::_install_dropped_zip(const String &in_file) {
	// Removed at shutdown.
	const Error err = DirAccess::rename_absolute(in_file, "/tmp/install.zip");
	if (err) {
		_show_error(vformat("Error importing the ZIP file: %d", err));
		return;
	}
	_install_project("/tmp/install.zip", in_file.get_file().get_basename().capitalize());
}

void ProjectManager::_add_dropped_folders(const PackedStringArray &in_files) {
	Ref<DirAccess> dir_access = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	PackedStringArray errors;
	PackedStringArray folders;
	const String home = "/home/web_user";
	for (const String &folder : in_files) {
		if (!dir_access->dir_exists(folder)) {
			errors.push_back(folder.ends_with(".zip") ? String("Importing multiple ZIP projects is not supported.") : vformat("Unrecognized file: %s", folder.get_file()));
			continue;
		}
		const String name = folder.get_file();
		const String target = home + "/" + name;
		if (dir_access->dir_exists(target)) {
			errors.push_back(vformat("Cannot import folder '%s', path already exists.", name));
			continue;
		}
		if (move_dropped_folder(folder.get_base_dir(), name, home, errors)) {
			folders.push_back(target);
		} else {
			remove_half_moved_folder(target);
		}
	}

	if (errors.size()) {
		_show_error(String("\n").join(errors));
	}
	project_list->find_projects_multiple(folders);
}

#else

void ProjectManager::_install_dropped_zip(const String &in_file) {
	_install_project(in_file, in_file.get_file().get_basename().capitalize());
}

void ProjectManager::_add_dropped_folders(const PackedStringArray &in_files) {
	// A dropped file stands for the folder it is in.
	Ref<DirAccess> dir_access = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	HashSet<String> folders_set;
	for (const String &file : in_files) {
		folders_set.insert(dir_access->dir_exists(file) ? file : file.get_base_dir());
	}
	RETURN_IF(folders_set.is_empty()); // Every path adds a folder, so only an empty drop gets here.

	PackedStringArray folders;
	for (const String &folder : folders_set) {
		folders.push_back(folder);
	}
	project_list->find_projects_multiple(folders);
}

#endif // WEB_ENABLED

void ProjectManager::_install_project(const String &in_zip_path, const String &in_title) {
	ProjectForm *form = project_dialog->get_form();
	form->set_mode(ProjectForm::MODE_INSTALL);
	form->set_zip_path(in_zip_path);
	form->set_zip_title(in_title);
	project_dialog->show_dialog();
}

void ProjectManager::_import_project() {
	project_dialog->get_form()->set_mode(ProjectForm::MODE_IMPORT);
	project_dialog->ask_for_path_and_show();
}

void ProjectManager::_clone_project() {
	project_clone->show_dialog();
}

void ProjectManager::_on_project_cloned(const String &in_path) {
	if (FileAccess::exists(in_path.path_join("project.orblit"))) {
		_on_project_created(in_path, false);
	} else {
		_show_error(vformat(TTR("The folder \"%s\" was copied, but it holds no Orblit project."), in_path));
	}
}

void ProjectManager::_new_project(const String &in_template_id) {
	body->hide();
	new_project_holder->show();
	new_project_page->open(in_template_id);
}

void ProjectManager::_new_project_closed() {
	new_project_holder->hide();
	body->show();
}

void ProjectManager::_connect_form(ProjectForm *in_form) {
	in_form->connect("projects_updated", member_callable(this, &ProjectManager::_on_projects_updated));
	in_form->connect("project_created", member_callable(this, &ProjectManager::_on_project_created));
	in_form->connect("project_duplicated", member_callable(this, &ProjectManager::_on_project_duplicated));
}

// There is one dialog, so with several projects selected it ends up on the last one.
void ProjectManager::_rename_project() {
	ProjectForm *form = project_dialog->get_form();
	for (const ProjectList::Item &project : project_list->get_selected_projects()) {
		form->set_project_name(project.project_name);
		form->set_project_path(project.path);
		form->set_mode(ProjectForm::MODE_RENAME);
		project_dialog->show_dialog();
	}
}

void ProjectManager::_duplicate_project() {
	_duplicate_project_with_action(POST_DUPLICATE_ACTION_NONE);
}

void ProjectManager::_duplicate_project_with_action(PostDuplicateAction in_action) {
	const Vector<ProjectList::Item> selected = project_list->get_selected_projects();
	if (selected.is_empty()) {
		return;
	}
	post_duplicate_action = in_action;

	// A plain copy is named as one. A backup before an upgrade is named after the old version.
	const ProjectList::Item &project = selected[0];
	const bool is_plain_copy = in_action == POST_DUPLICATE_ACTION_NONE;
	ProjectForm *form = project_dialog->get_form();
	form->set_mode(ProjectForm::MODE_DUPLICATE);
	form->set_project_name(vformat("%s (%s)", project.project_name, is_plain_copy ? "Copy" : project.project_version));
	form->set_original_project_path(project.path);
	form->set_duplicate_can_edit(is_plain_copy);
	project_dialog->show_dialog(false);
}

void ProjectManager::_show_project_in_file_manager() {
	for (const ProjectList::Item &project : project_list->get_selected_projects()) {
		OS::get_singleton()->shell_show_in_file_manager(project.path, true);
	}
}

void ProjectManager::_copy_project_path() {
	const Vector<ProjectList::Item> selected = project_list->get_selected_projects();
	if (!selected.is_empty()) {
		DisplaySystem::get_singleton()->clipboard_set(selected[0].path);
	}
}

void ProjectManager::_erase_project() {
	const int64_t count = project_list->get_selected_project_keys().size();
	if (count == 0) {
		return;
	}
	erase_ask_label->set_text(count >= 2 ? vformat(TTR("Remove %d projects from the list?"), count) : String(TTRC("Remove this project from the list?")));
	erase_ask->popup_centered();
}

void ProjectManager::_erase_missing_projects() {
	erase_missing_ask->set_text(TTRC("Remove all missing projects from the list?\nThe project folders' contents won't be modified."));
	erase_missing_ask->popup_centered();
}

void ProjectManager::_erase_project_confirm() {
	project_list->erase_selected_projects(false);
	_update_list_placeholder();
}

void ProjectManager::_erase_missing_projects_confirm() {
	project_list->erase_missing_projects();
	_update_list_placeholder();
}

void ProjectManager::_register_project(const String &in_path) {
	project_list->add_project(in_path, false);
	project_list->save_config();
}

void ProjectManager::_on_project_created(const String &in_path, bool in_edit) {
	_register_project(in_path);
	search_box->clear();
	project_list->ensure_project_visible(project_list->refresh_project(in_path));
	_update_list_placeholder();

	if (in_edit) {
		_open_selected_projects_check_warnings();
	}
	project_list->update_dock_menu();
}

void ProjectManager::_on_project_duplicated(const String &in_original_path, const String &in_duplicate_path, bool in_edit) {
	if (post_duplicate_action == POST_DUPLICATE_ACTION_NONE) {
		_on_project_created(in_duplicate_path, in_edit);
		return;
	}
	// The copy was a backup taken before an upgrade, so the original opens now.
	_register_project(in_duplicate_path);
	_open_selected_projects_with_migration();
	project_list->update_dock_menu();
	post_duplicate_action = POST_DUPLICATE_ACTION_NONE;
}

void ProjectManager::_on_projects_updated() {
	int index = 0;
	for (const ProjectList::Item &project : project_list->get_selected_projects()) {
		index = project_list->refresh_project(project.path);
	}
	if (index != -1) {
		project_list->ensure_project_visible(index);
	}
	project_list->update_dock_menu();
}

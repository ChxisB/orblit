/**************************************************************************/
/*  project_manager_input.cpp                                             */

#include "core/os/keyboard.h"
#include "editor/project_manager/project_list.h"
#include "editor/project_manager/project_manager.h"
#include "editor/settings/editor_settings.h"
#include "scene/stage/stage.h"
#include "scene/ui/box_container.h"
#include "scene/ui/line_edit.h"

// The list has no buttons for these, so they are registered here and read in shortcut_input.
void ProjectManager::_register_shortcuts() {
	ED_SHORTCUT("project_manager/edit_project", TTRC("Edit Project"), KeyModifierMask::CMD_OR_CTRL | Key::E);
	ED_SHORTCUT("project_manager/run_project", TTRC("Run Project"), KeyModifierMask::CMD_OR_CTRL | Key::R);
	// The F2 shortcut isn't overridden with Enter on macOS as Enter is already used to edit a project.
	ED_SHORTCUT("project_manager/rename_project", TTRC("Rename Project"), Key::F2);
	ED_SHORTCUT("project_manager/project_tags", TTRC("Manage Tags"), KeyModifierMask::CMD_OR_CTRL | Key::T);
	ED_SHORTCUT("project_manager/remove_project", TTRC("Remove Project"), Key::KEY_DELETE);
}

void ProjectManager::_project_list_menu_option(int in_option) {
	static const struct {
		int option;
		void (*run)(ProjectManager &);
	} actions[] = {
		{ ProjectList::MENU_EDIT, [](ProjectManager &manager) { manager._open_selected_projects(); } },
		{ ProjectList::MENU_EDIT_VERBOSE, [](ProjectManager &manager) {
			 manager.open_in_verbose_mode = true;
			 manager._open_selected_projects_check_warnings();
		 } },
		{ ProjectList::MENU_EDIT_RECOVERY, [](ProjectManager &manager) { manager._open_recovery_mode_ask(true); } },
		{ ProjectList::MENU_RUN, [](ProjectManager &manager) { manager._run_project_confirm(); } },
		{ ProjectList::MENU_SHOW_IN_FILE_MANAGER, [](ProjectManager &manager) { manager._show_project_in_file_manager(); } },
		{ ProjectList::MENU_COPY_PATH, [](ProjectManager &manager) { manager._copy_project_path(); } },
		{ ProjectList::MENU_RENAME, [](ProjectManager &manager) { manager._rename_project(); } },
		{ ProjectList::MENU_MANAGE_TAGS, [](ProjectManager &manager) { manager._manage_project_tags(); } },
		{ ProjectList::MENU_DUPLICATE, [](ProjectManager &manager) { manager._duplicate_project(); } },
		{ ProjectList::MENU_REMOVE, [](ProjectManager &manager) { manager._erase_project(); } },
	};
	for (const auto &action : actions) {
		if (action.option == in_option) {
			action.run(*this);
			return;
		}
	}
}

bool ProjectManager::_can_act_on_selection(bool in_allow_missing, bool in_single_only) const {
	const Vector<ProjectList::Item> selected = project_list->get_selected_projects();
	if (selected.is_empty() || (in_single_only && selected.size() > 1)) {
		return false;
	}
	for (const ProjectList::Item &item : selected) {
		if (item.missing && !in_allow_missing) {
			return false;
		}
	}
	return true;
}

bool ProjectManager::_handle_selection_shortcut(const Ref<InputEvent> &in_ev) {
	struct SelectionShortcut {
		const char *shortcut;
		void (ProjectManager::*run)();
		bool allow_missing;
		bool single_only;
	};
	static const SelectionShortcut shortcuts[] = {
		{ "project_manager/edit_project", &ProjectManager::_open_selected_projects_check_recovery_mode, false, false },
		{ "project_manager/run_project", &ProjectManager::_run_project, false, false },
		{ "project_manager/rename_project", &ProjectManager::_rename_project, false, false },
		{ "project_manager/project_tags", &ProjectManager::_manage_project_tags, false, true },
		{ "project_manager/remove_project", &ProjectManager::_erase_project, true, false },
	};

	for (const SelectionShortcut &entry : shortcuts) {
		if (ED_IS_SHORTCUT(entry.shortcut, in_ev) && _can_act_on_selection(entry.allow_missing, entry.single_only)) {
			(this->*entry.run)();
			return true;
		}
	}
	return false;
}

// Keys that move around or select in the list. Returns whether the key was used.
bool ProjectManager::_handle_list_key(const Ref<InputEventKey> &in_key) {
	const bool command = in_key->is_command_or_control_pressed();
	switch (in_key->get_keycode()) {
		case Key::HOME:
			project_list->ensure_project_visible(0);
			return true;
		case Key::END:
			project_list->ensure_project_visible(project_list->get_project_count() - 1);
			return true;
		case Key::F:
			if (command) {
				search_box->grab_focus();
			}
			return command;
		case Key::A:
			if (command && in_key->is_shift_pressed()) {
				project_list->deselect_all_visible_projects();
			} else if (command) {
				project_list->select_all_visible_projects();
			}
			// The A key is used up with or without Command.
			return true;
		default:
			return false;
	}
}

void ProjectManager::shortcut_input(const Ref<InputEvent> &in_ev) {
	RETURN_IF(in_ev.is_null());

	const Ref<InputEventKey> key = in_ev;
	if (key.is_null() || !key->is_pressed()) {
		return;
	}

	// macOS quits on Command and Q by itself.
#ifndef MACOS_ENABLED
	if (key->get_keycode_with_modifiers() == (KeyModifierMask::META | Key::Q)) {
		_dim_window();
		get_stage()->quit();
	}
#endif

	// The New project page covers the list, and an empty list has nothing to act on.
	if (!body->is_visible_in_stage() || project_list->get_project_count() == 0) {
		return;
	}

	if ((!key->is_echo() && _handle_selection_shortcut(in_ev)) || _handle_list_key(key)) {
		accept_event();
	}
}

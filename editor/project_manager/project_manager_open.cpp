/**************************************************************************/
/*  project_manager_open.cpp                                              */

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "editor/project_manager/project_list.h"
#include "editor/project_manager/project_manager.h"
#include "editor/project_manager/project_manager_rules.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/stage.h"
#include "scene/ui/check_box.h"
#include "startup/main.h"

// The command line for a child engine that works on one project.
static List<String> get_project_child_arguments(Main::CLIScope in_scope, const String &in_path) {
	List<String> arguments;
	for (const String &argument : Main::get_forwardable_cli_arguments(in_scope)) {
		arguments.push_back(argument);
	}
	arguments.push_back("--path");
	arguments.push_back(in_path);
	return arguments;
}

// Why a project cannot run yet, or an empty string.
static String get_project_run_problem(const ProjectList::Item &in_project) {
	if (in_project.main_scene.is_empty()) {
		return TTRC("Can't run project: Project has no main scene defined.\nPlease edit the project and set the main scene in the Project Settings under the \"Application\" category.");
	}
	// The substr drops the leading "res://".
	const String imported = in_project.path.path_join(ProjectSettings::get_singleton()->get_imported_files_path().substr(6));
	if (!DirAccess::exists(imported)) {
		return TTRC("Can't run project: Assets need to be imported first.\nPlease edit the project to trigger the initial import.");
	}
	return String();
}

// Wide enough for the questions asked before opening.
static Size2i get_open_question_size() {
	return Size2i(400.0 * EDSCALE, 0);
}

void ProjectManager::_open_selected_projects_check_recovery_mode() {
	const Vector<ProjectList::Item> selected = project_list->get_selected_projects();
	if (selected.is_empty() || selected[0].missing) {
		return;
	}
	open_in_verbose_mode = false;
	open_in_recovery_mode = false;
	// Set when the editor did not get through its last start with this project.
	if (selected[0].recovery_mode) {
		_open_recovery_mode_ask(false);
	} else {
		_open_selected_projects_check_warnings();
	}
}

void ProjectManager::_open_recovery_mode_ask(bool in_manual) {
	open_recovery_mode_ask->set_text(ProjectManagerRules::describe_recovery_mode(!in_manual));
	open_recovery_mode_ask->popup_centered(Size2(550, 70) * EDSCALE);
}

void ProjectManager::_answer_recovery_question(bool in_use_recovery) {
	open_recovery_mode_ask->hide();
	open_in_recovery_mode = in_use_recovery;
	_open_selected_projects_check_warnings();
}

// Opens one project that needs no decision, and asks before changing anything.
void ProjectManager::_open_selected_projects_check_warnings() {
	const int64_t count = project_list->get_selected_project_keys().size();
	if (count == 0) {
		return;
	}
	if (count > 1) {
		multi_open_ask->set_text(vformat(TTR("You requested to open %d projects in parallel. Do you confirm?\nNote that usual checks for engine version compatibility will be bypassed."), count));
		multi_open_ask->popup_centered(get_open_question_size());
		return;
	}

	const ProjectList::Item project = project_list->get_selected_projects()[0];
	if (project.missing) {
		return;
	}

	// The last question may have left any of these changed.
	ask_update_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_LEFT);
	ask_update_backup->set_pressed(false);
	ask_upgrade_tool->set_pressed(false);
	ask_update_backup->hide();
	ask_upgrade_tool->hide();
	ask_update_settings->get_ok_button()->set_text("OK");

	if (project.version < ProjectSettings::CONFIG_VERSION) {
		// A version of 0 means the file does not say.
		_ask_to_convert(project.version, project.project_name, project.path);
	} else if (project.version > ProjectSettings::CONFIG_VERSION) {
		_show_error(vformat(TTR("Can't open project \"%s\" at the following path:\n\n%s\n\nThe project settings were created by a newer engine version, whose settings are not compatible with this version."), project.project_name, project.path), get_open_question_size());
	} else if (!project.unsupported_features.is_empty()) {
		_ask_about_features(project.unsupported_features, project.control);
	} else {
		_open_selected_projects();
	}
}

void ProjectManager::_ask_to_convert(int in_config_version, const String &in_name, const String &in_path) {
	if (in_config_version == 0) {
		ask_update_label->set_text(vformat(TTR("The selected project \"%s\" does not specify its supported Orblit version in its configuration file (\"project.orblit\").\n\nProject path: %s\n\nIf you proceed with opening it, it will be converted to Orblit's current configuration file format.\n\nWarning: You won't be able to open the project with previous versions of the engine anymore."), in_name, in_path));
		ask_update_settings->popup_centered(get_open_question_size());
		return;
	}
	ask_update_label->set_text(vformat(TTR("The selected project \"%s\" was generated by an older engine version, and needs to be converted for this version.\n\nProject path: %s\n\nDo you want to convert it?\n\nWarning: You won't be able to open the project with previous versions of the engine anymore."), in_name, in_path));
	ask_update_settings->get_ok_button()->set_text(TTRC("Convert project.orblit"));
	ask_update_backup->show();
	ask_update_settings->popup_centered(get_open_question_size());
	// So that Enter does not convert by accident.
	ask_update_settings->get_cancel_button()->grab_focus();
}

void ProjectManager::_ask_about_features(const PackedStringArray &in_features, const ProjectListItemControl *in_item) {
	const ProjectManagerRules::FeatureWarning warning = ProjectManagerRules::describe_features(in_features);
	if (warning.offer_backup) {
		ask_update_backup->show();
	}
	if (warning.names_version && in_item->is_older_version()) {
		ask_upgrade_tool->show();
	}
	ask_update_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	ask_update_label->set_text(warning.text);
	ask_update_settings->popup_centered(get_open_question_size());
}

void ProjectManager::_open_selected_projects_with_migration() {
	// A backup opens the copy, so the duplicate dialog takes over.
	if (ask_update_backup->is_pressed() && project_list->get_selected_projects().size() == 1) {
		ask_update_settings->hide();
		ask_update_backup->set_pressed(false);
		_duplicate_project_with_action(POST_DUPLICATE_ACTION_OPEN);
		return;
	}
	_open_selected_projects();
	ask_upgrade_tool->set_pressed(false);
}

void ProjectManager::_open_selected_projects() {
	// Starting editors takes a while, most of all on the web.
	loading_label->show();

	for (const String &path : project_list->get_selected_project_keys()) {
		if (!_start_editor(path)) {
			loading_label->hide();
			return;
		}
	}

	project_list->project_opening_initiated = true;
	_dim_window();
	get_stage()->quit();
}

// Reports its own failure and returns false.
bool ProjectManager::_start_editor(const String &in_path) {
	if (!FileAccess::exists(in_path.path_join("project.orblit"))) {
		_show_error(vformat(TTR("Can't open project at '%s'.\nProject file doesn't exist or is inaccessible."), in_path));
		return false;
	}
	print_line("Editing project: " + in_path);

	List<String> arguments = get_project_child_arguments(Main::CLI_SCOPE_TOOL, in_path);
	arguments.push_back("--editor");
	const struct {
		bool wanted;
		const char *flag;
	} optional_flags[] = {
		{ open_in_recovery_mode, "--recovery-mode" },
		{ open_in_verbose_mode, "--verbose" },
		{ ask_upgrade_tool->is_pressed(), "--run-upgrade-tool" },
	};
	for (const auto &option : optional_flags) {
		if (option.wanted) {
			arguments.push_back(option.flag);
		}
	}

	const Error err = OS::get_singleton()->create_instance(arguments);
	if (err != OK) {
		_show_error(vformat(TTR("Can't open project at '%s'.\nFailed to start the editor."), in_path));
		PRINT_ERROR(vformat("Failed to start an editor instance for the project at '%s', error code %d.", in_path, err));
		return false;
	}
	return true;
}

void ProjectManager::_run_project() {
	const int64_t count = project_list->get_selected_project_keys().size();
	if (count > 1) {
		multi_run_ask->set_text(vformat(TTR("Are you sure to run %d projects at once?"), count));
		multi_run_ask->popup_centered();
	} else if (count == 1) {
		_run_project_confirm();
	}
}

void ProjectManager::_run_project_confirm() {
	for (const ProjectList::Item &project : project_list->get_selected_projects()) {
		const String problem = get_project_run_problem(project);
		if (!problem.is_empty()) {
			_show_error(problem);
			continue;
		}
		print_line("Running project: " + project.path);
		const Error err = OS::get_singleton()->create_instance(get_project_child_arguments(Main::CLI_SCOPE_PROJECT, project.path));
		RETURN_IF(err);
	}
}

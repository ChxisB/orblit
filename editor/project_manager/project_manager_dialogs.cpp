/**************************************************************************/
/*  project_manager_dialogs.cpp                                           */

#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/doc/editor_help.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/project_manager/project_clone.h"
#include "editor/project_manager/project_dialog.h"
#include "editor/project_manager/project_list.h"
#include "editor/project_manager/project_manager.h"
#include "editor/project_manager/quick_settings_dialog.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_about.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_icon_manager.h"
#include "scene/stage/stage.h"
#include "scene/ui/box_container.h"
#include "scene/ui/check_box.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/separator.h"

// A dialog that asks before one action. Cancel only closes it.
static ConfirmationDialog *make_project_question(const char *in_ok_text, const Callable &in_confirmed) {
	ConfirmationDialog *dialog = heap_new(ConfirmationDialog);
	dialog->set_ok_button_text(in_ok_text);
	dialog->get_ok_button()->connect(SCENE_NAME(pressed), in_confirmed);
	return dialog;
}

static CheckBox *add_update_option(VBoxContainer *in_parent, const char *in_text) {
	CheckBox *option = heap_new(CheckBox);
	option->set_text(in_text);
	option->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
	in_parent->add_child(option);
	return option;
}

// A heading, a line on what a click does and the row that holds the tags.
static HFlowContainer *add_tag_section(VBoxContainer *in_parent, const char *in_heading, const char *in_hint) {
	Label *heading = heap_new(Label(in_heading));
	in_parent->add_child(heading);
	heading->set_theme_type_variation("HeaderMedium");
	heading->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);

	Label *hint = heap_new(Label(in_hint));
	in_parent->add_child(hint);
	hint->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);

	HFlowContainer *tags = heap_new(HFlowContainer);
	in_parent->add_child(tags);
	tags->set_custom_minimum_size(Vector2(0, 100) * EDSCALE);
	return tags;
}

void ProjectManager::_build_dialogs() {
	quick_settings_dialog = heap_new(QuickSettingsDialog);
	add_child(quick_settings_dialog);
	quick_settings_dialog->connect("restart_required", member_callable(this, &ProjectManager::_restart_confirmed));

	_build_scan_dialog();
	_build_list_questions();
	_build_recovery_question();
	_build_update_question();
	_build_project_dialogs();
}

void ProjectManager::_build_scan_dialog() {
	scan_dir = heap_new(EditorFileDialog);
	scan_dir->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	scan_dir->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_DIR);
	// The file mode sets its own title, so this comes after it.
	scan_dir->set_title(TTRC("Select a Folder to Scan"));
	scan_dir->set_current_dir(GET_EDITOR_SETTING("filesystem/directories/default_project_path"));
	add_child(scan_dir);
	scan_dir->connect("dir_selected", member_callable(project_list, &ProjectList::find_projects));
}

// Removing from the list, and opening or running several projects at once.
void ProjectManager::_build_list_questions() {
	erase_missing_ask = make_project_question(TTRC("Remove All"), member_callable(this, &ProjectManager::_erase_missing_projects_confirm));
	erase_missing_ask->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(erase_missing_ask);

	erase_ask = make_project_question(TTRC("Remove"), member_callable(this, &ProjectManager::_erase_project_confirm));
	add_child(erase_ask);
	VBoxContainer *erase_column = heap_new(VBoxContainer);
	erase_ask->add_child(erase_column);
	erase_ask_label = heap_new(Label);
	erase_ask_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	erase_column->add_child(erase_ask_label);

	multi_open_ask = make_project_question(TTRC("Edit"), member_callable(this, &ProjectManager::_open_selected_projects));
	multi_open_ask->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(multi_open_ask);

	multi_run_ask = make_project_question(TTRC("Run"), member_callable(this, &ProjectManager::_run_project_confirm));
	multi_run_ask->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(multi_run_ask);
}

void ProjectManager::_build_recovery_question() {
	open_recovery_mode_ask = heap_new(ConfirmationDialog);
	open_recovery_mode_ask->set_min_size(Size2(550, 70) * EDSCALE);
	open_recovery_mode_ask->set_autowrap(true);
	open_recovery_mode_ask->add_button(TTRC("Edit normally"))->connect(SCENE_NAME(pressed), member_callable(this, &ProjectManager::_answer_recovery_question).bind(false));
	open_recovery_mode_ask->set_ok_button_text(TTRC("Edit in Recovery Mode"));
	open_recovery_mode_ask->get_ok_button()->connect(SCENE_NAME(pressed), member_callable(this, &ProjectManager::_answer_recovery_question).bind(true));
	add_child(open_recovery_mode_ask);
}

// Asked before opening a project that the editor would change.
void ProjectManager::_build_update_question() {
	ask_update_settings = heap_new(ConfirmationDialog);
	add_child(ask_update_settings);
	VBoxContainer *column = heap_new(VBoxContainer);
	ask_update_settings->add_child(column);

	ask_update_label = heap_new(Label);
	ask_update_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	ask_update_label->set_custom_minimum_size(Size2(300 * EDSCALE, 1));
	ask_update_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD);
	ask_update_label->set_v_size_flags(SIZE_EXPAND_FILL);
	column->add_child(ask_update_label);

	ask_update_backup = add_update_option(column, TTRC("Back Up Project First"));
	ask_upgrade_tool = add_update_option(column, TTRC("Upgrade All Project Files"));
	ask_upgrade_tool->set_tooltip_text(TTRC("Automatically runs the upgrade tool. This may take a while to finish. The editor may restart during the process."));
	ask_update_settings->get_ok_button()->connect(SCENE_NAME(pressed), member_callable(this, &ProjectManager::_open_selected_projects_with_migration));
}

void ProjectManager::_build_project_dialogs() {
	project_dialog = heap_new(ProjectDialog);
	_connect_form(project_dialog->get_form());
	add_child(project_dialog);

	project_clone = heap_new(ProjectClone);
	project_clone->connect("project_cloned", member_callable(this, &ProjectManager::_on_project_cloned));
	add_child(project_clone);

	error_dialog = heap_new(AcceptDialog);
	error_dialog->set_title(TTRC("Error"));
	add_child(error_dialog);
}

void ProjectManager::_build_tag_manage_dialog() {
	tag_manage_dialog = heap_new(ConfirmationDialog);
	add_child(tag_manage_dialog);
	tag_manage_dialog->set_title(TTRC("Manage Project Tags"));
	tag_manage_dialog->get_ok_button()->connect(SCENE_NAME(pressed), member_callable(this, &ProjectManager::_apply_project_tags));

	VBoxContainer *column = heap_new(VBoxContainer);
	tag_manage_dialog->add_child(column);
	project_tags = add_tag_section(column, TTRC("Project Tags"), TTRC("Click tag to remove it from the project."));
	column->add_child(heap_new(HSeparator));
	all_tags = add_tag_section(column, TTRC("All Tags"), TTRC("Click tag to add it to the project."));

	tag_edit_error = heap_new(Label);
	column->add_child(tag_edit_error);
	tag_edit_error->set_autowrap_mode(TextSystem::AUTOWRAP_WORD);
}

// Opened from the plus button at the end of the list of all tags.
void ProjectManager::_build_create_tag_dialog() {
	create_tag_dialog = heap_new(ConfirmationDialog);
	tag_manage_dialog->add_child(create_tag_dialog);
	create_tag_dialog->set_title(TTRC("Create New Tag"));
	create_tag_dialog->get_ok_button()->connect(SCENE_NAME(pressed), member_callable(this, &ProjectManager::_create_new_tag));

	VBoxContainer *column = heap_new(VBoxContainer);
	create_tag_dialog->add_child(column);
	column->add_child(heap_new(Label(TTRC("Tags are capitalized automatically when displayed."))));

	new_tag_name = heap_new(LineEdit);
	column->add_child(new_tag_name);
	new_tag_name->set_accessibility_name(TTRC("New Tag Name"));
	new_tag_name->set_placeholder(TTRC("example_tag (will display as Example Tag)"));
	new_tag_name->connect(SCENE_NAME(text_changed), member_callable(this, &ProjectManager::_set_new_tag_name));
	new_tag_name->connect(SCENE_NAME(text_submitted), member_callable(this, &ProjectManager::_create_new_tag).unbind(1));
	create_tag_dialog->connect("about_to_popup", member_callable(new_tag_name, &LineEdit::clear));
	create_tag_dialog->connect("about_to_popup", member_callable((Control *)new_tag_name, &Control::grab_focus).bind(false), CONNECT_DEFERRED);

	tag_error = heap_new(Label);
	tag_error->set_focus_mode(FOCUS_ACCESSIBILITY);
	column->add_child(tag_error);

	create_tag_btn = heap_new(Button);
	create_tag_btn->set_accessibility_name(TTRC("Create Tag"));
	all_tags->add_child(create_tag_btn);
	create_tag_btn->connect(SCENE_NAME(pressed), member_callable((Window *)create_tag_dialog, &Window::popup_centered).bind(Vector2i(500, 0) * EDSCALE));

	_set_new_tag_name("");
}

void ProjectManager::_show_error(const String &in_message, const Size2 &in_min_size) {
	error_dialog->set_text(in_message);
	error_dialog->popup_centered(in_min_size);
}

void ProjectManager::_show_about() {
	if (!about_dialog) {
		about_dialog = heap_new(EditorAbout);
		add_child(about_dialog);
	}
	about_dialog->popup_centered(Size2(780, 500) * EDSCALE);
}

void ProjectManager::_show_quick_settings() {
	// The settings controls need editor services that nothing else here loads.
	if (!EditorPropertyNameProcessor::get_singleton()) {
		add_child(heap_new(EditorPropertyNameProcessor));
		add_child(heap_new(EditorIconManager));
		EditorHelp::generate_doc();
	}
	quick_settings_dialog->popup_centered(Size2(640, 200) * EDSCALE);
}

void ProjectManager::_restart_confirmed() {
	const Error err = OS::get_singleton()->create_instance(OS::get_singleton()->get_cmdline_args());
	RETURN_IF(err);

	_dim_window();
	get_stage()->quit();
}

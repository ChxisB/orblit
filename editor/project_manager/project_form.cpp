/**************************************************************************/
/*  project_form.cpp                                                      */

#include "project_form.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/zip_io.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/version.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/project_manager/project_template.h"
#include "editor/project_manager/project_template_card.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_icons.h"
#include "editor/themes/editor_scale.h"
#include "editor/version_control/editor_vcs_interface.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/stage/http_request.h"
#include "scene/ui/box_container.h"
#include "scene/ui/check_box.h"
#include "scene/ui/check_button.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/panel.h"
#include "scene/ui/texture_rect.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_system.h"

void ProjectForm::_set_message(const String &in_msg_arg, MessageType in_type_arg, InputType in_input_type) {
	msg->set_text(in_msg_arg);

	if (in_type_arg == MESSAGE_ERROR) {
		invalid_state_flags.set_flag(InvalidStateFlag::INVALID_STATE_FLAG_PATH_INPUT);
	} else {
		invalid_state_flags.clear_flag(InvalidStateFlag::INVALID_STATE_FLAG_PATH_INPUT);
	}

	Ref<Texture2D> new_icon;
	switch (in_type_arg) {
		case MESSAGE_ERROR: {
			msg->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
			new_icon = get_editor_theme_icon(CACHED_NAME("StatusError"));
		} break;
		case MESSAGE_WARNING: {
			msg->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor)));
			new_icon = get_editor_theme_icon(CACHED_NAME("StatusWarning"));
		} break;
		case MESSAGE_SUCCESS: {
			// A good result is a quiet hint. The icon beside the field carries the green.
			msg->remove_theme_color_override(SCENE_NAME(font_color));
			new_icon = get_editor_theme_icon(CACHED_NAME("StatusSuccess"));
		} break;
	}

	if (in_input_type == PROJECT_PATH) {
		project_status_rect->set_texture(new_icon);
	} else if (in_input_type == INSTALL_PATH) {
		install_status_rect->set_texture(new_icon);
	}

	emit_signal(CACHED_NAME("changed"));
}

bool ProjectForm::is_ready() const {
	if (_is_downloading()) {
		return false;
	}
	BitField<InvalidStateFlag> blocking = invalid_state_flags;
	if (mode == MODE_NEW && step != STEP_CREATE) {
		// A step is held up only by its own checks, so Back never lands on a page that cannot go on.
		// The template step has none, because one card is always chosen.
		if (step != STEP_DETAILS) {
			blocking.clear_flag(INVALID_STATE_FLAG_PATH_INPUT);
		}
		if (step != STEP_RENDERER) {
			blocking.clear_flag(INVALID_STATE_FLAG_RENDERER_SELECT);
		}
	}
	return blocking.is_empty();
}

void ProjectForm::_show_step(int in_step_arg) {
	// The other modes are a single page, so they skip the steps.
	const bool stepped = mode == MODE_NEW;
	step = stepped ? CLAMP(in_step_arg, 0, STEP_COUNT - 1) : STEP_DETAILS;
	const bool details = step == STEP_DETAILS;

	start_git->set_visible(stepped && details);
	template_container->set_visible(stepped && step == STEP_TEMPLATE);
	renderer_container->set_visible(stepped && step == STEP_RENDERER);
	summary_container->set_visible(stepped && step == STEP_CREATE);
	project_path_container->set_visible(!stepped || details);
	msg->set_visible(!stepped || details);

	if (stepped) {
		name_container->set_visible(details);
		if (step == STEP_CREATE) {
			_fill_summary();
		}
	}
	emit_signal(CACHED_NAME("changed"));
}

void ProjectForm::_fill_summary() {
	const Button *renderer = Object::cast_to<Button>(renderer_button_group->get_pressed_button());
	const int template_index = ProjectTemplates::find_index(get_template_id());
	summary_values[0]->set_text(template_index < 0 ? String() : atr(ProjectTemplates::get_entry(template_index).title));
	summary_values[1]->set_text(project_name->get_text().strip_edges());
	summary_values[2]->set_text(project_path->get_text());
	summary_values[2]->set_tooltip_text(project_path->get_text());
	summary_values[3]->set_text(renderer ? atr(String(renderer->get_meta(CACHED_NAME("title")))) : String());
	summary_values[4]->set_text(start_git->is_pressed() ? TTR("On") : TTR("Off"));
}

int ProjectForm::get_step() const {
	return step;
}

String ProjectForm::get_template_id() const {
	const ProjectTemplateCard *chosen = nullptr;
	for (const ProjectTemplateCard *card : template_cards) {
		if (card->get_button()->is_pressed()) {
			chosen = card;
		}
	}
	return chosen ? String(chosen->get_id()) : String();
}

void ProjectForm::choose_template(const String &in_id_arg) {
	for (ProjectTemplateCard *card : template_cards) {
		if (String(card->get_id()) == in_id_arg) {
			card->get_button()->set_pressed(true);
		}
	}
}

void ProjectForm::back() {
	if (_is_downloading()) {
		kit_request->cancel_request();
		_validate_path();
		emit_signal(CACHED_NAME("changed"));
	}
	_show_step(step - 1);
}

void ProjectForm::next() {
	// Enter in a field comes here too, and it must not do what a disabled button would not.
	if (!is_ready()) {
		return;
	}
	if (mode == MODE_NEW && step != STEP_CREATE) {
		_show_step(step + 1);
		return;
	}
	submit();
}

void ProjectForm::_fail_submit(const String &in_msg_arg) {
	_set_message(in_msg_arg, MESSAGE_ERROR);
	// Only the first step shows a message, so a new project goes back to where the person can read it.
	if (mode == MODE_NEW) {
		_show_step(STEP_DETAILS);
	}
}

String ProjectForm::get_dialog_title() const {
	switch (mode) {
		case MODE_IMPORT:
			return TTRC("Import Existing Project");
		case MODE_INSTALL:
			return TTR("Install Project:") + " " + zip_title;
		case MODE_RENAME:
			return TTRC("Rename Project");
		case MODE_DUPLICATE:
			return TTRC("Duplicate Project");
		case MODE_NEW:
			break;
	}
	// A new project has a page of its own, with a heading for each step.
	return String();
}

String ProjectForm::get_action_text() const {
	switch (mode) {
		case MODE_IMPORT:
			return TTRC("Import");
		case MODE_INSTALL:
			return TTRC("Install");
		case MODE_RENAME:
			return TTRC("Rename");
		case MODE_DUPLICATE:
			return TTRC("Duplicate");
		case MODE_NEW:
			break;
	}
	return String();
}

static bool is_zip_file(Ref<DirAccess> in_d, const String &in_path) {
	return in_path.get_extension() == "zip" && in_d->file_exists(in_path);
}

// Over the length limit on purpose: the checks run in order and each one stops the rest.
void ProjectForm::_validate_path() {
	_set_message("", MESSAGE_SUCCESS, PROJECT_PATH);
	_set_message("", MESSAGE_SUCCESS, INSTALL_PATH);

	if (project_name->get_text().strip_edges().is_empty()) {
		_set_message(TTRC("It would be a good idea to name your project."), MESSAGE_ERROR);
		return;
	}

	Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	String path = project_path->get_text().simplify_path();

	String target_path = path;
	InputType target_path_input_type = PROJECT_PATH;

	if (mode == MODE_IMPORT) {
		if (path.get_file().strip_edges() == "project.orblit") {
			path = path.get_base_dir();
			project_path->set_text(path);
		}

		if (is_zip_file(d, path)) {
			zip_path = path;
		} else if (is_zip_file(d, path.strip_edges())) {
			zip_path = path.strip_edges();
		} else {
			zip_path = "";
		}

		if (!zip_path.is_empty()) {
			target_path = install_path->get_text().simplify_path();
			target_path_input_type = INSTALL_PATH;

			create_dir->show();
			install_path_container->show();

			Ref<FileAccess> io_fa;
			zlib_filefunc_def io = zipio_create_io(&io_fa);

			unzFile pkg = unzOpen2(zip_path.utf8().get_data(), &io);
			if (!pkg) {
				_set_message(TTRC("Invalid \".zip\" project file; it is not in ZIP format."), MESSAGE_ERROR);
				unzClose(pkg);
				return;
			}

			int ret = unzGoToFirstFile(pkg);
			while (ret == UNZ_OK) {
				unz_file_info info;
				char fname[16384];
				ret = unzGetCurrentFileInfo(pkg, &info, fname, 16384, nullptr, 0, nullptr, 0);
				RETURN_IF_MSG(ret != UNZ_OK, "Failed to get current file info.");

				String name = String::utf8(fname);

				// Skip the __MACOSX directory created by macOS's built-in file zipper.
				if (name.begins_with("__MACOSX")) {
					ret = unzGoToNextFile(pkg);
					continue;
				}

				if (name.get_file() == "project.orblit") {
					break; // ret == UNZ_OK.
				}

				ret = unzGoToNextFile(pkg);
			}

			if (ret == UNZ_END_OF_LIST_OF_FILE) {
				_set_message(TTRC("Invalid \".zip\" project file; it doesn't contain a \"project.orblit\" file."), MESSAGE_ERROR);
				unzClose(pkg);
				return;
			}

			unzClose(pkg);
		} else if (d->dir_exists(path) && d->file_exists(path.path_join("project.orblit"))) {
			zip_path = "";

			create_dir->hide();
			install_path_container->hide();

			_set_message(TTRC("Valid project found at path."), MESSAGE_SUCCESS);
		} else {
			create_dir->hide();
			install_path_container->hide();

			_set_message(TTRC("Please choose a \"project.orblit\", a directory with one, or a \".zip\" file."), MESSAGE_ERROR);
			return;
		}
	}

	if (target_path.is_relative_path()) {
		_set_message(TTRC("The path specified is invalid."), MESSAGE_ERROR, target_path_input_type);
		return;
	}

	if (target_path.get_file() != OS::get_singleton()->get_safe_dir_name(target_path.get_file())) {
		_set_message(TTRC("The directory name specified contains invalid characters or trailing whitespace."), MESSAGE_ERROR, target_path_input_type);
		return;
	}

	String working_dir = d->get_current_dir();
	String executable_dir = OS::get_singleton()->get_executable_path().get_base_dir();
	if (target_path == working_dir || target_path == executable_dir) {
		_set_message(TTRC("Creating a project at the engine's working directory or executable directory is not allowed, as it would prevent the project manager from starting."), MESSAGE_ERROR, target_path_input_type);
		return;
	}

	// The OS class has no home directory query, so the environment gives it.
#ifdef WINDOWS_ENABLED
	String home_dir = OS::get_singleton()->get_environment("USERPROFILE");
#else
	String home_dir = OS::get_singleton()->get_environment("HOME");
#endif
	String documents_dir = OS::get_singleton()->get_system_dir(OS::SYSTEM_DIR_DOCUMENTS);
	if (target_path == home_dir || target_path == documents_dir) {
		_set_message(TTRC("You cannot save a project at the selected path. Please create a subfolder or choose a new path."), MESSAGE_ERROR, target_path_input_type);
		return;
	}

	is_folder_empty = true;
	if (mode == MODE_NEW || mode == MODE_INSTALL || mode == MODE_DUPLICATE || (mode == MODE_IMPORT && target_path_input_type == InputType::INSTALL_PATH)) {
		if (create_dir->is_pressed()) {
			if (!d->dir_exists(target_path.get_base_dir())) {
				_set_message(TTRC("The parent directory of the path specified doesn't exist."), MESSAGE_ERROR, target_path_input_type);
				return;
			}

			if (d->dir_exists(target_path)) {
				// The path is not necessarily empty here, but we will update the message later if it isn't.
				_set_message(TTRC("The project folder already exists and is empty."), MESSAGE_SUCCESS, target_path_input_type);
			} else {
				_set_message(TTRC("The project folder will be automatically created."), MESSAGE_SUCCESS, target_path_input_type);
			}
		} else {
			if (!d->dir_exists(target_path)) {
				_set_message(TTRC("The path specified doesn't exist."), MESSAGE_ERROR, target_path_input_type);
				return;
			}

			// The path is not necessarily empty here, but we will update the message later if it isn't.
			_set_message(TTRC("The project folder exists and is empty."), MESSAGE_SUCCESS, target_path_input_type);
		}

		// Check if the directory is empty. Not an error, but we want to warn the user.
		if (d->change_dir(target_path) == OK) {
			d->list_dir_begin();
			String n = d->get_next();
			while (!n.is_empty()) {
				if (n[0] != '.') {
					// Allow `.`, `..` (reserved current/parent folder names)
					// and hidden files/folders to be present.
					// For instance, this lets users initialize a Git repository
					// and still be able to create a project in the directory afterwards.
					is_folder_empty = false;
					break;
				}
				n = d->get_next();
			}
			d->list_dir_end();

			// Every template writes main.oscn, so an existing one would be lost.
			if (mode == MODE_NEW && d->file_exists("main.oscn")) {
				_set_message(TTRC("The selected folder already has a main.oscn. Choose another folder."), MESSAGE_ERROR, target_path_input_type);
				return;
			}

			if (!is_folder_empty) {
				_set_message(TTRC("The selected path is not empty. Choosing an empty folder is highly recommended."), MESSAGE_WARNING, target_path_input_type);
			}
		}
	}

	// Check if the target path is a subdirectory of original when duplicating
	if (mode == MODE_DUPLICATE) {
		String base_path = original_project_path;
		String duplicate_target = target_path;

		// Ensure the paths end with a slash
		if (!base_path.ends_with("/")) {
			base_path += "/";
		}

		if (!duplicate_target.ends_with("/")) {
			duplicate_target += "/";
		}

		bool is_subdirectory_or_equal;

		if (d->is_case_sensitive(base_path) || d->is_case_sensitive(duplicate_target)) {
			is_subdirectory_or_equal = duplicate_target.begins_with(base_path);
		} else {
			base_path = base_path.to_lower();
			String target_lower = duplicate_target.to_lower();
			is_subdirectory_or_equal = target_lower.begins_with(base_path);
		}

		if (is_subdirectory_or_equal) {
			_set_message(TTRC("Cannot duplicate a project into itself."), MESSAGE_ERROR, target_path_input_type);
		}
	}
}

String ProjectForm::_get_target_path() {
	if (mode == MODE_NEW || mode == MODE_INSTALL || mode == MODE_DUPLICATE) {
		return project_path->get_text();
	} else if (mode == MODE_IMPORT) {
		return install_path->get_text();
	} else {
		RETURN_VALUE_AFTER_ERROR("");
	}
}
void ProjectForm::_set_target_path(const String &in_text) {
	if (mode == MODE_NEW || mode == MODE_INSTALL || mode == MODE_DUPLICATE) {
		project_path->set_text(in_text);
	} else if (mode == MODE_IMPORT) {
		install_path->set_text(in_text);
	} else {
		RETURN_AFTER_ERROR();
	}
}

void ProjectForm::_update_target_auto_dir() {
	String new_auto_dir;
	if (mode == MODE_NEW || mode == MODE_INSTALL || mode == MODE_DUPLICATE) {
		new_auto_dir = project_name->get_text();
	} else if (mode == MODE_IMPORT) {
		new_auto_dir = project_path->get_text().get_file().get_basename();
	}
	int naming_convention = (int)GET_EDITOR_SETTING("project_manager/directory_naming_convention");
	switch (naming_convention) {
		case 0: // No Convention
			break;
		case 1: // kebab-case
			new_auto_dir = new_auto_dir.to_kebab_case();
			break;
		case 2: // snake_case
			new_auto_dir = new_auto_dir.to_snake_case();
			break;
		case 3: // camelCase
			new_auto_dir = new_auto_dir.to_camel_case();
			break;
		case 4: // PascalCase
			new_auto_dir = new_auto_dir.to_pascal_case();
			break;
		case 5: // Title Case
			new_auto_dir = new_auto_dir.capitalize();
			break;
		default:
			RETURN_AFTER_ERROR_MSG("Invalid directory naming convention.");
			break;
	}
	new_auto_dir = OS::get_singleton()->get_safe_dir_name(new_auto_dir);

	if (create_dir->is_pressed()) {
		String target_path = _get_target_path();

		if (target_path.get_file() == auto_dir) {
			// Update target dir name to new project name / ZIP name.
			target_path = target_path.get_base_dir().path_join(new_auto_dir);
		}

		_set_target_path(target_path);
	}

	auto_dir = new_auto_dir;
}

void ProjectForm::_create_dir_toggled(bool in_pressed) {
	String target_path = _get_target_path();

	if (create_dir->is_pressed()) {
		// (Re-)append target dir name.
		if (last_custom_target_dir.is_empty()) {
			target_path = target_path.path_join(auto_dir);
		} else {
			target_path = target_path.path_join(last_custom_target_dir);
		}
	} else {
		// Strip any trailing slash.
		target_path = target_path.rstrip("/\\");
		// Save and remove target dir name.
		if (target_path.get_file() == auto_dir) {
			last_custom_target_dir = "";
		} else {
			last_custom_target_dir = target_path.get_file();
		}
		target_path = target_path.get_base_dir();
	}

	_set_target_path(target_path);
	_validate_path();
}

void ProjectForm::_project_name_changed() {
	if (mode == MODE_NEW || mode == MODE_INSTALL || mode == MODE_DUPLICATE) {
		_update_target_auto_dir();
	}

	_validate_path();
}

void ProjectForm::_project_path_changed() {
	if (mode == MODE_IMPORT) {
		_update_target_auto_dir();
	}

	_validate_path();
}

void ProjectForm::_install_path_changed() {
	_validate_path();
}

void ProjectForm::_browse_project_path() {
	String path = project_path->get_text();
	if (path.is_relative_path()) {
		path = GET_EDITOR_SETTING("filesystem/directories/default_project_path");
	}
	if (mode == MODE_IMPORT && install_path->is_visible_in_stage()) {
		// Select last ZIP file.
		fdialog_project->set_current_path(path);
	} else if ((mode == MODE_NEW || mode == MODE_INSTALL || mode == MODE_DUPLICATE) && create_dir->is_pressed()) {
		// Select parent directory of project path.
		fdialog_project->set_current_dir(path.get_base_dir());
	} else {
		// Select project path.
		fdialog_project->set_current_dir(path);
	}

	if (mode == MODE_IMPORT) {
		fdialog_project->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_ANY);
		fdialog_project->clear_filters();
		fdialog_project->add_filter("project.orblit", vformat("%s %s", ORBLIT_VERSION_NAME, TTR("Project")));
		fdialog_project->add_filter("*.zip", TTR("ZIP File"));
	} else {
		fdialog_project->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_DIR);
	}

	emit_signal(CACHED_NAME("browse_started"));
	fdialog_project->popup_file_dialog();
}

void ProjectForm::_browse_install_path() {
	RETURN_IF_MSG(mode != MODE_IMPORT, "Install path is only used for MODE_IMPORT.");

	String path = install_path->get_text();
	if (path.is_relative_path() || !DirAccess::dir_exists_absolute(path)) {
		path = GET_EDITOR_SETTING("filesystem/directories/default_project_path");
	}
	if (create_dir->is_pressed()) {
		// Select parent directory of install path.
		fdialog_install->set_current_dir(path.get_base_dir());
	} else {
		// Select install path.
		fdialog_install->set_current_dir(path);
	}

	fdialog_install->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_DIR);
	fdialog_install->popup_file_dialog();
}

void ProjectForm::_project_path_selected(const String &in_path) {
	emit_signal(CACHED_NAME("browse_finished"));

	if (create_dir->is_pressed() && (mode == MODE_NEW || mode == MODE_INSTALL || mode == MODE_DUPLICATE)) {
		// Replace parent directory, but keep target dir name.
		project_path->set_text(in_path.path_join(project_path->get_text().get_file()));
	} else {
		project_path->set_text(in_path);
	}

	_project_path_changed();

	if (install_path->is_visible_in_stage()) {
		// ZIP is selected; focus install path.
		install_path->grab_focus();
	} else {
		emit_signal(CACHED_NAME("action_focus_requested"));
	}
}

void ProjectForm::_install_path_selected(const String &in_path) {
	RETURN_IF_MSG(mode != MODE_IMPORT, "Install path is only used for MODE_IMPORT.");

	if (create_dir->is_pressed()) {
		// Replace parent directory, but keep target dir name.
		install_path->set_text(in_path.path_join(install_path->get_text().get_file()));
	} else {
		install_path->set_text(in_path);
	}

	_install_path_changed();

	emit_signal(CACHED_NAME("action_focus_requested"));
}

void ProjectForm::_reset_name() {
	project_name->set_text(TTR("New Game Project"));
}

void ProjectForm::_renderer_selected() {
	if (!renderer_button_group->get_pressed_button()) {
		return;
	}

	const String renderer_type = renderer_button_group->get_pressed_button()->get_meta(CACHED_NAME("rendering_method"));
	// Forward+ and Mobile draw through RenderingDevice. Compatibility uses OpenGL.
	const bool rd_error = renderer_type != "gl_compatibility" && !rendering_device_supported;

	rd_not_supported->set_visible(rd_error);
	if (rd_error) {
		// Needs to be set here since theme colors aren't available at startup.
		rd_not_supported->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
		invalid_state_flags.set_flag(InvalidStateFlag::INVALID_STATE_FLAG_RENDERER_SELECT);
	} else {
		invalid_state_flags.clear_flag(InvalidStateFlag::INVALID_STATE_FLAG_RENDERER_SELECT);
	}

	emit_signal(CACHED_NAME("changed"));
}

void ProjectForm::_nonempty_confirmation_ok_pressed() {
	is_folder_empty = true;
	submit();
}

String ProjectForm::_get_kit_zip(const String &in_id_arg) const {
	return OS::get_singleton()->get_temp_path().path_join("orblit_starter_kit_" + in_id_arg + ".zip");
}

bool ProjectForm::_is_downloading() const {
	return kit_request->get_http_client_status() != HTTPClient::STATUS_DISCONNECTED;
}

// A failed download can be tried again, so it warns and leaves the form ready, where an error would hold it until the path changes.
void ProjectForm::_fail_download(const String &in_msg_arg) {
	_set_message(in_msg_arg, MESSAGE_WARNING);
	_show_step(STEP_DETAILS);
}

void ProjectForm::_ask_to_download() {
	if (!download_confirmation) {
		download_confirmation = heap_new(ConfirmationDialog);
		download_confirmation->set_title(TTRC("Download the starter kit?"));
		download_confirmation->set_text(TTRC("The network mode is offline. This starter kit is a project on GitHub, and creating it downloads the project once.\n\nThe network mode stays as it is."));
		download_confirmation->get_ok_button()->set_text(TTRC("Download"));
		download_confirmation->get_ok_button()->connect(SCENE_NAME(pressed), member_callable(this, &ProjectForm::_download_confirmation_ok_pressed));
		add_child(download_confirmation);
	}
	download_confirmation->popup_centered();
}

void ProjectForm::_download_confirmation_ok_pressed() {
	download_confirmed = true;
	submit();
}

void ProjectForm::_download_kit() {
	const bool online = int(GET_EDITOR_SETTING("network/connection/network_mode")) == EditorSettings::NETWORK_ONLINE;
	if (!online && !download_confirmed) {
		_ask_to_download();
		return;
	}
	download_confirmed = false;
	const String id = get_template_id();
	kit_request->set_download_file(_get_kit_zip(id));
	if (kit_request->request(ProjectTemplates::get_download_url(id)) != OK) {
		_fail_download(TTRC("Couldn't start the download of the starter kit."));
		return;
	}
	_set_message(TTRC("Downloading the starter kit..."), MESSAGE_WARNING);
}

void ProjectForm::_kit_downloaded(int in_result, int in_code, const PackedStringArray &in_headers, const PackedByteArray &in_body) {
	if (in_result != HTTPRequest::RESULT_SUCCESS || in_code != 200) {
		_fail_download(vformat(TTR("Couldn't download the starter kit (result %d, response %d). Check the connection and try again."), in_result, in_code));
		return;
	}
	kit_ready_id = get_template_id();
	submit();
}

// Over the length limit on purpose: each mode shares the early exits, and the ZIP paths have no tests to split it behind.
void ProjectForm::submit() {
	// Before we create a project, check that the target folder is empty.
	// If not, we need to ask the user if they're sure they want to do this.
	if (!is_folder_empty) {
		if (!nonempty_confirmation) {
			nonempty_confirmation = heap_new(ConfirmationDialog);
			nonempty_confirmation->set_flag(Window::FLAG_RESIZE_DISABLED, true);
			nonempty_confirmation->set_title(TTRC("Warning: This folder is not empty"));
			nonempty_confirmation->set_text(TTRC("You are about to create a Orblit project in a non-empty folder.\nThe entire contents of this folder will be imported as project resources!\n\nAre you sure you wish to continue?"));
			nonempty_confirmation->get_ok_button()->connect(SCENE_NAME(pressed), member_callable(this, &ProjectForm::_nonempty_confirmation_ok_pressed));
			add_child(nonempty_confirmation);
		}
		nonempty_confirmation->popup_centered();
		return;
	}

	// A starter kit is fetched first. Once its zip is here, it installs as any other zip does.
	const String template_id = get_template_id();
	const bool is_kit = mode == MODE_NEW && ProjectTemplates::is_download(template_id);
	const bool has_zip = kit_ready_id == template_id;
	// The zip serves one install, so a retry after a failure downloads it again.
	kit_ready_id = String();
	if (is_kit && !has_zip) {
		_download_kit();
		return;
	}
	const Mode kind = is_kit ? MODE_INSTALL : mode;
	if (is_kit) {
		zip_path = _get_kit_zip(template_id);
	}

	String path = project_path->get_text();

	if (kind == MODE_NEW) {
		if (create_dir->is_pressed()) {
			Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
			if (!d->dir_exists(path) && d->make_dir(path) != OK) {
				_fail_submit(TTRC("Couldn't create project directory, check permissions."));
				return;
			}
		}

		PackedStringArray project_features = ProjectSettings::get_required_features();
		ProjectSettings::CustomMap initial_settings;

		// Be sure to change this code if/when renderers are changed.
		// Default values are "forward_plus" for the main setting, "mobile" for the mobile override,
		// and "gl_compatibility" for the web override.
		String renderer_type = renderer_button_group->get_pressed_button()->get_meta(CACHED_NAME("rendering_method"));
		initial_settings["rendering/renderer/rendering_method"] = renderer_type;

		EditorSettings::get_singleton()->set("project_manager/default_renderer", renderer_type);
		EditorSettings::get_singleton()->save();

		if (renderer_type == "forward_plus") {
			project_features.push_back("Forward Plus");
		} else if (renderer_type == "mobile") {
			project_features.push_back("Mobile");
		} else if (renderer_type == "gl_compatibility") {
			project_features.push_back("GL Compatibility");
			// Also change the default renderer for the mobile override.
			initial_settings["rendering/renderer/rendering_method.mobile"] = "gl_compatibility";
		} else {
			PRINT_WARNING("Unknown renderer type. Please report this as a bug on GitHub.");
		}

		project_features.sort();
		initial_settings["application/config/features"] = project_features;
		initial_settings["application/config/name"] = project_name->get_text().strip_edges();
		initial_settings["application/config/icon"] = "res://icon.svg";
		ProjectSettings::CustomMap extra_settings = EditorNode::get_initial_settings();
		for (const KeyValue<String, Variant> &extra_setting : extra_settings) {
			// Merge with other initial settings defined above.
			initial_settings[extra_setting.key] = extra_setting.value;
		}

		Error err = ProjectTemplates::apply(get_template_id(), path, initial_settings);
		if (err != OK) {
			_fail_submit(TTRC("Couldn't create the first scene in project path."));
			return;
		}

		err = ProjectSettings::get_singleton()->save_custom(path.path_join("project.orblit"), initial_settings, Vector<String>(), false);
		if (err != OK) {
			_fail_submit(TTRC("Couldn't create project.orblit in project path."));
			return;
		}

		// Store default project icon in SVG format.
		Ref<FileAccess> fa_icon = FileAccess::open(path.path_join("icon.svg"), FileAccess::WRITE, &err);
		if (err != OK) {
			_fail_submit(TTRC("Couldn't create icon.svg in project path."));
			return;
		}
		fa_icon->store_string(get_default_project_icon());

		const EditorVCSInterface::VCSMetadata vcs_metadata = start_git->is_pressed() ? EditorVCSInterface::VCSMetadata::GIT : EditorVCSInterface::VCSMetadata::NONE;
		EditorVCSInterface::create_vcs_metadata_files(vcs_metadata, path);
		if (vcs_metadata == EditorVCSInterface::VCSMetadata::GIT) {
			EditorVCSInterface::start_git_repository(path);
		}

		// Ensures external editors and IDEs use UTF-8 encoding.
		const String editor_config_path = path.path_join(".editorconfig");
		Ref<FileAccess> f = FileAccess::open(editor_config_path, FileAccess::WRITE);
		if (f.is_null()) {
			// .editorconfig isn't so critical.
			PRINT_ERROR("Couldn't create .editorconfig in project path.");
		} else {
			f->store_line("root = true");
			f->store_line("");
			f->store_line("[*]");
			f->store_line("charset = utf-8");
			f->close();
			FileAccess::set_hidden_attribute(editor_config_path, true);
		}
	}

	// Two cases for importing a ZIP.
	switch (kind) {
		case MODE_IMPORT: {
			if (zip_path.is_empty()) {
				break;
			}

			path = install_path->get_text().simplify_path();
			[[fallthrough]];
		}
		case MODE_INSTALL: {
			RETURN_IF(zip_path.is_empty());

			Ref<FileAccess> io_fa;
			zlib_filefunc_def io = zipio_create_io(&io_fa);

			unzFile pkg = unzOpen2(zip_path.utf8().get_data(), &io);
			if (!pkg) {
				dialog_error->set_text(TTRC("Error opening package file, not in ZIP format."));
				dialog_error->popup_centered();
				return;
			}

			// Find the first directory with a "project.orblit".
			String zip_root;
			int ret = unzGoToFirstFile(pkg);
			while (ret == UNZ_OK) {
				unz_file_info info;
				char fname[16384];
				unzGetCurrentFileInfo(pkg, &info, fname, 16384, nullptr, 0, nullptr, 0);
				RETURN_IF_MSG(ret != UNZ_OK, "Failed to get current file info.");

				String name = String::utf8(fname);

				// Skip the __MACOSX directory created by macOS's built-in file zipper.
				if (name.begins_with("__MACOSX")) {
					ret = unzGoToNextFile(pkg);
					continue;
				}

				if (name.get_file() == "project.orblit") {
					zip_root = name.get_base_dir();
					break;
				}

				ret = unzGoToNextFile(pkg);
			}

			if (ret == UNZ_END_OF_LIST_OF_FILE) {
				_fail_submit(TTRC("Invalid \".zip\" project file; it doesn't contain a \"project.orblit\" file."));
				unzClose(pkg);
				return;
			}

			if (create_dir->is_pressed()) {
				Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
				if (!d->dir_exists(path) && d->make_dir(path) != OK) {
					_fail_submit(TTRC("Couldn't create project directory, check permissions."));
					return;
				}
			}

			ret = unzGoToFirstFile(pkg);

			Vector<String> failed_files;
			Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
			while (ret == UNZ_OK) {
				//get filename
				unz_file_info info;
				char fname[16384];
				ret = unzGetCurrentFileInfo(pkg, &info, fname, 16384, nullptr, 0, nullptr, 0);
				RETURN_IF_MSG(ret != UNZ_OK, "Failed to get current file info.");

				String name = String::utf8(fname);

				// Skip the __MACOSX directory created by macOS's built-in file zipper.
				if (name.begins_with("__MACOSX")) {
					ret = unzGoToNextFile(pkg);
					continue;
				}

				String rel_path = name.trim_prefix(zip_root);
				if (orblit_unzip_name_escapes(rel_path)) { // Would write outside the project.
					failed_files.push_back(rel_path);
				} else if (rel_path.is_empty()) { // Root.
				} else if (rel_path.ends_with("/")) { // Directory.
					da->make_dir_recursive(path.path_join(rel_path));
				} else { // File.
					// A zip may hold a file without listing its directories. Create them first.
					da->make_dir_recursive(path.path_join(rel_path).get_base_dir());

					Vector<uint8_t> uncomp_data;
					uncomp_data.resize(info.uncompressed_size);

					unzOpenCurrentFile(pkg);
					ret = unzReadCurrentFile(pkg, uncomp_data.ptrw(), uncomp_data.size());
					BREAK_IF_MSG(ret < 0, vformat("An error occurred while attempting to read from file: %s. This file will not be used.", rel_path));
					unzCloseCurrentFile(pkg);

					Ref<FileAccess> f = FileAccess::open(path.path_join(rel_path), FileAccess::WRITE);
					if (f.is_valid()) {
						f->store_buffer(uncomp_data.ptr(), uncomp_data.size());
					} else {
						failed_files.push_back(rel_path);
					}
				}

				ret = unzGoToNextFile(pkg);
			}

			unzClose(pkg);

			if (failed_files.size()) {
				String err_msg = TTR("The following files failed extraction from package:") + "\n\n";
				for (int i = 0; i < failed_files.size(); i++) {
					if (i > 15) {
						err_msg += "\nAnd " + itos(failed_files.size() - i) + " more files.";
						break;
					}
					err_msg += failed_files[i] + "\n";
				}

				dialog_error->set_text(err_msg);
				dialog_error->popup_centered();
				return;
			}
		} break;
		default: {
		} break;
	}

	if (kind == MODE_DUPLICATE) {
		Ref<DirAccess> dir = DirAccess::open(original_project_path);
		Error err = FAILED;
		if (dir.is_valid()) {
			err = dir->copy_dir(".", path, -1, true);
		}
		if (err != OK) {
			dialog_error->set_text(vformat(TTR("Couldn't duplicate project (error %d)."), err));
			dialog_error->popup_centered();
			return;
		}
	}

	if (kind == MODE_RENAME || kind == MODE_INSTALL || kind == MODE_DUPLICATE) {
		// Load project.orblit as ConfigFile to set the new name.
		ConfigFile cfg;
		String project_orblit = path.path_join("project.orblit");
		Error err = cfg.load(project_orblit);
		if (err != OK) {
			dialog_error->set_text(vformat(TTR("Couldn't load project at '%s' (error %d). It may be missing or corrupted."), project_orblit, err));
			dialog_error->popup_centered();
			return;
		}
		cfg.set_value("application", "config/name", project_name->get_text().strip_edges());
		err = cfg.save(project_orblit);
		if (err != OK) {
			dialog_error->set_text(vformat(TTR("Couldn't save project at '%s' (error %d)."), project_orblit, err));
			dialog_error->popup_centered();
			return;
		}
	}

	if (is_kit) {
		DirAccess::remove_absolute(zip_path);
		zip_path = String();
	}

	emit_signal(CACHED_NAME("finished"));
	if (kind == MODE_NEW || kind == MODE_IMPORT || kind == MODE_INSTALL) {
#ifdef ANDROID_ENABLED
		// Create a .nomedia file to hide assets from media apps on Android.
		// Android 11 has some issues with nomedia files, so it's disabled there. See GH-106479, GH-105399 for details.
		// NOTE: Nomedia file is also handled during the first filesystem scan. See editor_file_system.cpp -> EditorFileSystem::scan().
		String sdk_version = OS::get_singleton()->get_version().get_slicec('.', 0);
		if (sdk_version != "30") {
			const String nomedia_file_path = path.path_join(".nomedia");
			Ref<FileAccess> f2 = FileAccess::open(nomedia_file_path, FileAccess::WRITE);
			if (f2.is_null()) {
				// .nomedia isn't so critical.
				PRINT_ERROR("Couldn't create .nomedia in project path.");
			} else {
				f2->close();
			}
		}
#endif
		emit_signal(CACHED_NAME("project_created"), path, mode == MODE_NEW || edit_check_box->is_pressed());
	} else if (kind == MODE_DUPLICATE) {
		emit_signal(CACHED_NAME("project_duplicated"), original_project_path, path, edit_check_box->is_visible() && edit_check_box->is_pressed());
	} else if (kind == MODE_RENAME) {
		emit_signal(CACHED_NAME("projects_updated"));
	}
}

void ProjectForm::set_zip_path(const String &in_path) {
	zip_path = in_path;
}

void ProjectForm::set_zip_title(const String &in_title) {
	zip_title = in_title;
}

void ProjectForm::set_original_project_path(const String &in_path) {
	original_project_path = in_path;
}

void ProjectForm::set_duplicate_can_edit(bool in_duplicate_can_edit) {
	duplicate_can_edit = in_duplicate_can_edit;
}

void ProjectForm::set_mode(Mode in_mode) {
	mode = in_mode;
}

void ProjectForm::set_project_name(const String &in_name_arg) {
	project_name->set_text(in_name_arg);
}

void ProjectForm::set_project_path(const String &in_path) {
	project_path->set_text(in_path);
}

void ProjectForm::ask_for_path() {
	_reset_name();
	_browse_project_path();
}

void ProjectForm::prepare(bool in_reset_name) {
	if (mode == MODE_RENAME) {
		// Name and path are set in `ProjectManager::_rename_project`.
		project_path->set_editable(false);

		create_dir->hide();
		project_status_rect->hide();
		project_browse->hide();
		edit_check_box->hide();

		name_container->show();
		install_path_container->hide();

		member_callable((Control *)project_name, &Control::grab_focus).call_deferred(false);
		member_callable(project_name, &LineEdit::select_all).call_deferred();
	} else {
		if (in_reset_name) {
			_reset_name();
		}
		project_path->set_editable(true);

		if (mode == MODE_DUPLICATE) {
			const String original_dir = original_project_path.get_base_dir();
			project_path->set_text(original_dir);
			install_path->set_text(original_dir);
		} else {
			String fav_dir = GET_EDITOR_SETTING("filesystem/directories/default_project_path");
			fav_dir = fav_dir.simplify_path();
			if (fav_dir.is_empty()) {
				fav_dir = DirAccess::create(DirAccess::ACCESS_FILESYSTEM)->get_current_dir();
			}
			project_path->set_text(fav_dir);
			install_path->set_text(fav_dir);
		}

		create_dir->show();
		project_status_rect->show();
		project_browse->show();

		if (mode == MODE_IMPORT) {
			name_container->hide();
			install_path_container->hide();
			edit_check_box->show();

			// Project path dialog is also opened; no need to change focus.
		} else if (mode == MODE_NEW) {
			if (!rendering_device_checked) {
				rendering_device_supported = DisplaySystem::is_rendering_device_supported();

				if (!rendering_device_supported) {
					List<BaseButton *> buttons;
					renderer_button_group->get_buttons(&buttons);
					for (BaseButton *button : buttons) {
						if (button->get_meta(CACHED_NAME("rendering_method")) == "gl_compatibility") {
							button->set_pressed(true);
							break;
						}
					}
				}
				_renderer_selected();
				rendering_device_checked = true;
			}

			name_container->show();
			install_path_container->hide();
			edit_check_box->hide();

			member_callable((Control *)project_name, &Control::grab_focus).call_deferred(false);
			member_callable(project_name, &LineEdit::select_all).call_deferred();
		} else if (mode == MODE_INSTALL) {
			project_name->set_text(zip_title);

			name_container->show();
			install_path_container->hide();
			edit_check_box->show();

			member_callable((Control *)project_path, &Control::grab_focus).call_deferred(false);
		} else if (mode == MODE_DUPLICATE) {
			name_container->show();
			install_path_container->hide();
			edit_check_box->set_visible(duplicate_can_edit);

			member_callable((Control *)project_name, &Control::grab_focus).call_deferred(false);
			member_callable(project_name, &LineEdit::select_all).call_deferred();
		}

		auto_dir = "";
		last_custom_target_dir = "";
		_update_target_auto_dir();
		if (create_dir->is_pressed()) {
			// Append `auto_dir` to target path.
			_create_dir_toggled(true);
		}
	}

	template_cards[0]->get_button()->set_pressed(true);
	_show_step(STEP_TEMPLATE);
	_validate_path();
}

void ProjectForm::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			project_browse->set_button_icon(get_editor_theme_icon(CACHED_NAME("FolderBrowse")));
			install_browse->set_button_icon(get_editor_theme_icon(CACHED_NAME("FolderBrowse")));

			const Color icon_color = get_theme_color(CACHED_NAME("icon_color"), CACHED_NAME("RendererCardBody"));
			for (TextureRect *icon : renderer_icons) {
				icon->set_texture(get_editor_theme_icon(StringName(icon->get_meta(CACHED_NAME("icon_name")))));
				icon->set_self_modulate(icon_color);
			}
		} break;
		case NOTIFICATION_START: {
			fdialog_project = heap_new(EditorFileDialog);
			fdialog_project->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
			fdialog_project->connect("dir_selected", member_callable(this, &ProjectForm::_project_path_selected));
			fdialog_project->connect("file_selected", member_callable(this, &ProjectForm::_project_path_selected));
			fdialog_project->connect("canceled", member_callable(this, &ProjectForm::_browse_canceled), CONNECT_DEFERRED);

			// A window that holds the form hides while a file is picked, and a child would hide with it.
			// So the file dialog goes beside that window. The main window has no parent, so it holds it.
			Entity *host = get_window();
			Entity *parent = host->get_parent() ? host->get_parent() : host;
			member_callable(parent, &Entity::add_child).call_deferred(fdialog_project, false, Entity::INTERNAL_MODE_DISABLED);
		} break;
	}
}

void ProjectForm::_browse_canceled() {
	// A cancelled import has nothing to return to.
	if (mode != MODE_IMPORT) {
		emit_signal(CACHED_NAME("browse_finished"));
	}
}

void ProjectForm::register_members() {
	ADD_SIGNAL(MethodInfo("project_created"));
	ADD_SIGNAL(MethodInfo("project_duplicated"));
	ADD_SIGNAL(MethodInfo("projects_updated"));
	// The form changed what it shows or whether it can go on.
	ADD_SIGNAL(MethodInfo("changed"));
	// The work is done, just before the result signal.
	ADD_SIGNAL(MethodInfo("finished"));
	ADD_SIGNAL(MethodInfo("browse_started"));
	ADD_SIGNAL(MethodInfo("browse_finished"));
	ADD_SIGNAL(MethodInfo("action_focus_requested"));
}

static Label *_make_field_label(const char *in_text) {
	Label *label = heap_new(Label);
	label->set_theme_type_variation("FieldLabel");
	label->set_text(in_text);
	return label;
}

struct RendererOption {
	const char *title;
	const char *detail;
	const char *method;
	const char *icon;
};

// A card that cannot be chosen stays in the row, dimmed, with the reason as its tooltip.
// A build with every renderer never calls it.
[[maybe_unused]] static void _disable_renderer_card(Button *in_card, const char *in_reason) {
	in_card->set_disabled(true);
	in_card->set_tooltip_text(in_reason);
	in_card->get_parent_control()->set_modulate(Color(1, 1, 1, 0.5));
}

// The button under the card draws the box and takes the click. The labels lie over it and let the click through.
Button *ProjectForm::_add_renderer_card(HBoxContainer *in_row_arg, const RendererOption &in_option) {
	MarginContainer *slot = heap_new(MarginContainer);
	slot->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	in_row_arg->add_child(slot);

	Button *card = heap_new(Button);
	card->set_theme_type_variation("RendererCard");
	card->set_toggle_mode(true);
	card->set_button_group(renderer_button_group);
	card->set_accessibility_name(in_option.title);
	card->set_meta(CACHED_NAME("rendering_method"), in_option.method);
	card->set_meta(CACHED_NAME("title"), in_option.title);
	card->connect(SCENE_NAME(pressed), member_callable(this, &ProjectForm::_renderer_selected));
	slot->add_child(card);

	MarginContainer *body = heap_new(MarginContainer);
	body->set_theme_type_variation("RendererCardBody");
	body->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	slot->add_child(body);

	VBoxContainer *text = heap_new(VBoxContainer);
	text->add_theme_constant_override("separation", 0);
	text->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	body->add_child(text);

	TextureRect *icon = heap_new(TextureRect);
	icon->set_meta(CACHED_NAME("icon_name"), in_option.icon);
	icon->set_custom_minimum_size(Size2(24, 24) * EDSCALE);
	icon->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	icon->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	icon->set_h_size_flags(Control::SIZE_SHRINK_BEGIN);
	text->add_child(icon);
	renderer_icons.push_back(icon);

	Label *title = heap_new(Label);
	title->set_theme_type_variation("RendererCardTitle");
	title->set_text(in_option.title);
	text->add_child(title);

	Label *detail = heap_new(Label);
	detail->set_theme_type_variation("RendererCardDetail");
	detail->set_text(in_option.detail);
	detail->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	text->add_child(detail);
	return card;
}

HFlowContainer *ProjectForm::_add_template_section(const char *in_title, const char *in_note) {
	VBoxContainer *section = heap_new(VBoxContainer);
	section->add_theme_constant_override("separation", 0);
	template_container->add_child(section);

	Label *title = heap_new(Label);
	title->set_theme_type_variation("TemplateSectionTitle");
	title->set_text(in_title);
	section->add_child(title);

	Label *note = heap_new(Label);
	note->set_theme_type_variation("TemplateSectionNote");
	note->set_text(in_note);
	note->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	section->add_child(note);

	HFlowContainer *grid = heap_new(HFlowContainer);
	grid->add_theme_constant_override("h_separation", EDSCALE_RND(12));
	grid->add_theme_constant_override("v_separation", EDSCALE_RND(12));
	section->add_child(grid);
	return grid;
}

void ProjectForm::_build_template_step() {
	template_container = heap_new(VBoxContainer);
	template_container->add_theme_constant_override("separation", EDSCALE_RND(28));
	add_child(template_container);
	template_button_group.instantiate();

	// One grid for each section, in the order of ProjectTemplates::Section.
	HFlowContainer *const grids[] = {
		_add_template_section(TTRC("Basics"), TTRC("Start from an empty scene or a small level.")),
		_add_template_section(TTRC("Demo games"), TTRC("Finished games to play, then open and change. Each one downloads from GitHub when you create the project.")),
		_add_template_section(TTRC("Showcase scenes"), TTRC("Scenes to build on, or to open and see how they work. Each one downloads from GitHub when you create the project.")),
	};

	for (int i = 0; i < ProjectTemplates::get_count(); i++) {
		const ProjectTemplates::Entry &entry = ProjectTemplates::get_entry(i);
		ProjectTemplateCard *card = heap_new(ProjectTemplateCard(entry, template_button_group));
		grids[entry.section]->add_child(card);
		template_cards.push_back(card);
	}
	template_cards[0]->get_button()->set_pressed(true);
}

void ProjectForm::_build_renderer_step() {
	renderer_container = heap_new(VBoxContainer);
	add_child(renderer_container);
	renderer_button_group.instantiate();

	HBoxContainer *cards = heap_new(HBoxContainer);
	cards->add_theme_constant_override("separation", EDSCALE_RND(16));
	renderer_container->add_child(cards);

	String default_renderer_type = "forward_plus";
	if (EditorSettings::get_singleton()->has_setting("project_manager/default_renderer")) {
		default_renderer_type = EditorSettings::get_singleton()->get_setting("project_manager/default_renderer");
	}

	Button *rs_button = _add_renderer_card(cards, { TTRC("Forward+"), TTRC("Best quality on desktop. Fog, water and many lights."), "forward_plus", "RendererForward" });
#if !defined(RD_ENABLED) || !defined(FORWARD_RD_ENABLED)
	_disable_renderer_card(rs_button, TTRC("Either RenderingDevice or the Forward+ rendering method was disabled at compile time."));
#endif
	if (default_renderer_type == "forward_plus") {
		rs_button->set_pressed(true);
	}
	rs_button = _add_renderer_card(cards, { TTRC("Mobile"), TTRC("Balanced for phones and desktop."), "mobile", "RendererMobile" });
#if !defined(RD_ENABLED) || !defined(MOBILE_RD_ENABLED)
	_disable_renderer_card(rs_button, TTRC("Either RenderingDevice or the Mobile rendering method was disabled at compile time."));
#endif
	if (default_renderer_type == "mobile") {
		rs_button->set_pressed(true);
	}
	rs_button = _add_renderer_card(cards, { TTRC("Compatibility"), TTRC("Widest support, web included. Fewer effects."), "gl_compatibility", "RendererCompatibility" });
#if !defined(GLES3_ENABLED)
	_disable_renderer_card(rs_button, "");
#endif
#if defined(GLES3_ENABLED)
	if (default_renderer_type == "gl_compatibility") {
		rs_button->set_pressed(true);
	}
#endif

	rd_not_supported = heap_new(Label);
	rd_not_supported->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	rd_not_supported->set_text(vformat(TTR("RenderingDevice-based methods not available on this GPU:\n%s\nPlease use the Compatibility renderer."), RenderingSystem::get_singleton()->get_video_adapter_name()));
	rd_not_supported->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	rd_not_supported->set_custom_minimum_size(Size2(200, 0) * EDSCALE);
	rd_not_supported->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	rd_not_supported->set_visible(false);
	renderer_container->add_child(rd_not_supported);
}

// A row of the last step: what it is, then its value, with a hairline between rows.
HBoxContainer *ProjectForm::_add_summary_row(int in_index, const char *in_key) {
	if (in_index > 0) {
		Panel *rule = heap_new(Panel);
		rule->set_theme_type_variation("SummaryRule");
		rule->set_custom_minimum_size(Size2(0, 1) * EDSCALE);
		summary_container->add_child(rule);
	}

	HBoxContainer *row = heap_new(HBoxContainer);
	row->set_custom_minimum_size(Size2(0, 38) * EDSCALE);
	summary_container->add_child(row);

	Label *key = heap_new(Label);
	key->set_theme_type_variation("ProjectSummaryKey");
	key->set_text(in_key);
	key->set_custom_minimum_size(Size2(120, 0) * EDSCALE);
	key->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	row->add_child(key);
	return row;
}

void ProjectForm::_build_summary() {
	summary_container = heap_new(VBoxContainer);
	summary_container->add_theme_constant_override("separation", 0);
	add_child(summary_container);

	const char *summary_keys[] = { TTRC("Template"), TTRC("Name"), TTRC("Location"), TTRC("Renderer"), TTRC("Git") };
	for (int i = 0; i < 5; i++) {
		HBoxContainer *row = _add_summary_row(i, summary_keys[i]);

		Label *value = heap_new(Label);
		value->set_theme_type_variation(i == 2 ? "ProjectSummaryPath" : "ProjectSummaryValue");
		value->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
		value->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		value->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
		value->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
		row->add_child(value);
		summary_values[i] = value;
	}
}

// Over the length limit on purpose: it builds one widget tree and the order of the children is the layout.
ProjectForm::ProjectForm() {
	name_container = heap_new(VBoxContainer);
	add_child(name_container);

	name_container->add_child(_make_field_label(TTRC("Project name")));

	project_name = heap_new(LineEdit);
	project_name->set_virtual_keyboard_show_on_focus(false);
	project_name->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	project_name->set_accessibility_name(TTRC("Project name"));
	name_container->add_child(project_name);

	project_path_container = heap_new(VBoxContainer);
	add_child(project_path_container);

	HBoxContainer *pphb_label = heap_new(HBoxContainer);
	project_path_container->add_child(pphb_label);

	Label *path_label = _make_field_label(TTRC("Location"));
	path_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	pphb_label->add_child(path_label);

	create_dir = heap_new(CheckButton);
	create_dir->set_text(TTRC("Create Folder"));
	create_dir->set_theme_type_variation("ProjectFormSwitch");
	create_dir->set_pressed(true);
	pphb_label->add_child(create_dir);
	create_dir->connect(SCENE_NAME(toggled), member_callable(this, &ProjectForm::_create_dir_toggled));

	HBoxContainer *pphb = heap_new(HBoxContainer);
	project_path_container->add_child(pphb);

	project_path = heap_new(LineEdit);
	project_path->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	project_path->set_accessibility_name(TTRC("Location"));
	project_path->set_structured_text_bidi_override(TextSystem::STRUCTURED_TEXT_FILE);
	pphb->add_child(project_path);

	install_path_container = heap_new(VBoxContainer);
	add_child(install_path_container);

	install_path_container->add_child(_make_field_label(TTRC("Install location")));

	HBoxContainer *iphb = heap_new(HBoxContainer);
	install_path_container->add_child(iphb);

	install_path = heap_new(LineEdit);
	install_path->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	install_path->set_accessibility_name(TTRC("Install location"));
	install_path->set_structured_text_bidi_override(TextSystem::STRUCTURED_TEXT_FILE);
	iphb->add_child(install_path);

	// status icon
	project_status_rect = heap_new(TextureRect);
	project_status_rect->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	pphb->add_child(project_status_rect);

	project_browse = heap_new(Button);
	project_browse->set_text(TTRC("Browse"));
	project_browse->connect(SCENE_NAME(pressed), member_callable(this, &ProjectForm::_browse_project_path));
	pphb->add_child(project_browse);

	// install status icon
	install_status_rect = heap_new(TextureRect);
	install_status_rect->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	iphb->add_child(install_status_rect);

	install_browse = heap_new(Button);
	install_browse->set_text(TTRC("Browse"));
	install_browse->connect(SCENE_NAME(pressed), member_callable(this, &ProjectForm::_browse_install_path));
	iphb->add_child(install_browse);

	msg = heap_new(Label);
	msg->set_theme_type_variation("ProjectFormMessage");
	msg->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	msg->set_accessibility_live(AccessibilitySystemEnums::LIVE_POLITE);
	msg->set_custom_minimum_size(Size2(200, 0) * EDSCALE);
	msg->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	add_child(msg);

	start_git = heap_new(CheckButton);
	start_git->set_text(TTRC("Start a Git repository"));
	start_git->set_theme_type_variation("ProjectFormSwitch");
	start_git->set_pressed(true);
	add_child(start_git);

	_build_template_step();
	_build_renderer_step();
	_build_summary();

	fdialog_install = heap_new(EditorFileDialog);
	fdialog_install->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	add_child(fdialog_install);

	Control *spacer2 = heap_new(Control);
	spacer2->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	add_child(spacer2);

	edit_check_box = heap_new(CheckBox);
	edit_check_box->set_text(TTRC("Edit Now"));
	edit_check_box->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
	edit_check_box->set_pressed(true);
	add_child(edit_check_box);

	project_name->connect(SCENE_NAME(text_changed), member_callable(this, &ProjectForm::_project_name_changed).unbind(1));
	project_name->connect(SCENE_NAME(text_submitted), member_callable(this, &ProjectForm::next).unbind(1));

	project_path->connect(SCENE_NAME(text_changed), member_callable(this, &ProjectForm::_project_path_changed).unbind(1));
	project_path->connect(SCENE_NAME(text_submitted), member_callable(this, &ProjectForm::next).unbind(1));

	install_path->connect(SCENE_NAME(text_changed), member_callable(this, &ProjectForm::_install_path_changed).unbind(1));
	install_path->connect(SCENE_NAME(text_submitted), member_callable(this, &ProjectForm::next).unbind(1));

	fdialog_install->connect("dir_selected", member_callable(this, &ProjectForm::_install_path_selected));
	fdialog_install->connect("file_selected", member_callable(this, &ProjectForm::_install_path_selected));

	dialog_error = heap_new(AcceptDialog);
	add_child(dialog_error);

	kit_request = heap_new(HTTPRequest);
	kit_request->set_https_proxy(GET_EDITOR_SETTING("network/http_proxy/host"), GET_EDITOR_SETTING("network/http_proxy/port"));
	// The largest kit is about 150 MB, so a slow line needs minutes.
	kit_request->set_timeout(900.0);
	add_child(kit_request);
	kit_request->connect("request_completed", member_callable(this, &ProjectForm::_kit_downloaded));
}

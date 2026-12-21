/**************************************************************************/
/*  project_form.h                                                        */

#pragma once

#include "scene/ui/box_container.h"
#include "scene/ui/dialogs.h"

class Button;
class CheckBox;
class CheckButton;
class EditorFileDialog;
class HFlowContainer;
class HTTPRequest;
class LineEdit;
class ProjectTemplateCard;
class TextureRect;
struct RendererOption;

// The fields and the work of making, importing, installing, renaming or duplicating a project.
// A host window or page shows it and decides what its buttons look like.
class ProjectForm : public VBoxContainer {
	ORBLIT_CLASS(ProjectForm, VBoxContainer);
	friend class TestProjectFormAccessor;

public:
	enum Mode {
		MODE_NEW,
		MODE_IMPORT,
		MODE_INSTALL,
		MODE_RENAME,
		MODE_DUPLICATE,
	};

	// A new project takes four steps. The other modes show one page.
	enum Step {
		STEP_TEMPLATE,
		STEP_DETAILS,
		STEP_RENDERER,
		STEP_CREATE,
		STEP_COUNT,
	};

private:
	enum MessageType {
		MESSAGE_ERROR,
		MESSAGE_WARNING,
		MESSAGE_SUCCESS,
	};

	enum InputType {
		PROJECT_PATH,
		INSTALL_PATH,
	};

	enum InvalidStateFlag {
		INVALID_STATE_FLAG_NONE = 0,
		INVALID_STATE_FLAG_PATH_INPUT = 1 << 0,
		INVALID_STATE_FLAG_RENDERER_SELECT = 1 << 1,
	};

	Mode mode = MODE_NEW;
	int step = STEP_TEMPLATE;
	bool is_folder_empty = true;
	ConfirmationDialog *nonempty_confirmation = nullptr;

	CheckButton *create_dir = nullptr;
	Button *project_browse = nullptr;
	Button *install_browse = nullptr;
	VBoxContainer *name_container = nullptr;
	VBoxContainer *project_path_container = nullptr;
	VBoxContainer *install_path_container = nullptr;

	VBoxContainer *template_container = nullptr;
	Vector<ProjectTemplateCard *> template_cards;
	Ref<ButtonGroup> template_button_group;

	VBoxContainer *renderer_container = nullptr;
	Vector<TextureRect *> renderer_icons;
	CheckButton *start_git = nullptr;
	Ref<ButtonGroup> renderer_button_group;
	bool rendering_device_supported = false;
	bool rendering_device_checked = false;
	Label *rd_not_supported = nullptr;

	Label *msg = nullptr;
	LineEdit *project_name = nullptr;
	LineEdit *project_path = nullptr;
	LineEdit *install_path = nullptr;
	TextureRect *project_status_rect = nullptr;
	TextureRect *install_status_rect = nullptr;

	VBoxContainer *summary_container = nullptr;
	Label *summary_values[5] = {};

	CheckBox *edit_check_box = nullptr;

	EditorFileDialog *fdialog_project = nullptr;
	EditorFileDialog *fdialog_install = nullptr;
	AcceptDialog *dialog_error = nullptr;

	String zip_path;
	String zip_title;

	// A starter kit is a zip in a repository. It is downloaded first, then installed like any other zip.
	HTTPRequest *kit_request = nullptr;
	// The template whose zip has been downloaded and waits to be installed. Empty when none does.
	String kit_ready_id;
	// The editor starts offline, so the first download of a session asks. The answer serves one download.
	ConfirmationDialog *download_confirmation = nullptr;
	bool download_confirmed = false;

	String original_project_path;
	bool duplicate_can_edit = false;

	BitField<InvalidStateFlag> invalid_state_flags = INVALID_STATE_FLAG_NONE;

	void _set_message(const String &in_msg_arg, MessageType in_type_arg, InputType input_type = PROJECT_PATH);
	void _fail_submit(const String &in_msg_arg);
	void _show_step(int in_step_arg);
	void _fill_summary();
	void _build_template_step();
	HFlowContainer *_add_template_section(const char *in_title, const char *in_note);
	void _build_renderer_step();
	Button *_add_renderer_card(HBoxContainer *in_row_arg, const RendererOption &in_option);
	void _build_summary();
	HBoxContainer *_add_summary_row(int in_index, const char *in_key);
	void _validate_path();

	// Project path for MODE_NEW and MODE_INSTALL. Install path for MODE_IMPORT.
	// Install path is only visible when importing a ZIP.
	String _get_target_path();
	void _set_target_path(const String &in_text);

	// Calculated from project name / ZIP name.
	String auto_dir;

	// Updates `auto_dir`. If the target path dir name is equal to `auto_dir` (the default state), the target path is also updated.
	void _update_target_auto_dir();

	// While `create_dir` is disabled, stores the last target path dir name, or an empty string if equal to `auto_dir`.
	String last_custom_target_dir;
	void _create_dir_toggled(bool in_pressed);

	void _project_name_changed();
	void _project_path_changed();
	void _install_path_changed();

	void _browse_project_path();
	void _browse_install_path();
	void _browse_canceled();

	void _project_path_selected(const String &in_path);
	void _install_path_selected(const String &in_path);

	void _reset_name();
	void _renderer_selected();
	void _nonempty_confirmation_ok_pressed();

	String _get_kit_zip(const String &in_id_arg) const;
	bool _is_downloading() const;
	void _fail_download(const String &in_msg_arg);
	void _ask_to_download();
	void _download_confirmation_ok_pressed();
	void _download_kit();
	void _kit_downloaded(int in_result, int in_code, const PackedStringArray &in_headers, const PackedByteArray &in_body);

protected:
	static void register_members();
	void _notification(int in_what);

public:
	void set_mode(Mode in_mode);
	void set_project_name(const String &in_name_arg);
	void set_project_path(const String &in_path);
	void set_zip_path(const String &in_path);
	void set_zip_title(const String &in_title);
	void set_original_project_path(const String &in_path);
	void set_duplicate_can_edit(bool in_duplicate_can_edit);

	int get_step() const;
	// The id of the template the first step has chosen.
	String get_template_id() const;
	// Picks a template by id. An unknown id leaves the choice as it was.
	void choose_template(const String &in_id_arg);
	// True when the checks of the current step pass, so the host can offer its action.
	// It is false while a starter kit downloads.
	bool is_ready() const;
	String get_dialog_title() const;
	String get_action_text() const;

	// Fills the fields for the mode and goes back to the first step.
	void prepare(bool in_reset_name = true);
	void ask_for_path();

	// Next on a step goes to the following one. On the last step, and in the other modes, it does the work.
	void next();
	void back();
	void submit();

	ProjectForm();
};

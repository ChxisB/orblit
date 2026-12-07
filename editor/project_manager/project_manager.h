/**************************************************************************/
/*  project_manager.h                                                     */

#pragma once

#include "scene/ui/dialogs.h"
#include "scene/ui/scroll_container.h"

class CheckBox;
class EditorAbout;
class EditorFileDialog;
class EditorTitleBar;
class HBoxContainer;
class HFlowContainer;
class LineEdit;
class MarginContainer;
class NewProjectPage;
class OptionButton;
class PanelContainer;
class PopupMenu;
class ProjectDialog;
class ProjectForm;
class ProjectList;
class QuickSettingsDialog;
class RichTextLabel;
class TabContainer;
class VBoxContainer;

class ProjectManager : public Control {
	ORBLIT_CLASS(ProjectManager, Control);

	static ProjectManager *singleton;

	// Utility data.

	static Ref<Texture2D> _file_dialog_get_icon(const String &in_path);
	static Ref<Texture2D> _file_dialog_get_thumbnail(const String &in_path);

	HashMap<String, Ref<Texture2D>> icon_type_cache;

	void _build_icon_type_cache(Ref<Theme> in_theme);

	enum PostDuplicateAction {
		POST_DUPLICATE_ACTION_NONE,
		POST_DUPLICATE_ACTION_OPEN,
	};

	PostDuplicateAction post_duplicate_action = POST_DUPLICATE_ACTION_NONE;

	// Main layout.

	Ref<Theme> theme;

	void _update_size_limits();
	void _update_theme(bool in_skip_creation = false);
	void _titlebar_resized();

	MarginContainer *root_container = nullptr;
	Panel *background_panel = nullptr;
	VBoxContainer *main_vbox = nullptr;
	HBoxContainer *body = nullptr;

	EditorTitleBar *title_bar = nullptr;
	Control *left_menu_spacer = nullptr;
	Control *right_menu_spacer = nullptr;
	Button *title_bar_logo = nullptr;
	VBoxContainer *main_view_toggles = nullptr;
	Button *quick_settings_button = nullptr;
	Button *learn_button = nullptr;
	VBoxContainer *project_list_sidebar = nullptr;

	int compact_mode_threshold = 0;
	void _update_compact_mode(bool in_reset_threshold = false);
	void _build_sidebar(Control *in_parent);
	Button *_add_nav_button(VBoxContainer *in_column, const String &in_text, const String &in_tooltip, const Callable &in_pressed);

	enum MainViewTab {
		MAIN_VIEW_START,
		MAIN_VIEW_PROJECTS,
		MAIN_VIEW_MAX
	};

	MainViewTab current_main_view = MAIN_VIEW_PROJECTS;
	HashMap<MainViewTab, Control *> main_view_map;
	HashMap<MainViewTab, Button *> main_view_toggle_map;

	PanelContainer *main_view_container = nullptr;
	Ref<ButtonGroup> main_view_toggles_group;

	Button *_add_main_view(MainViewTab in_id_arg, const String &in_name_arg, const Ref<Texture2D> &in_icon, Control *in_view_control);
	void _set_main_view_icon(MainViewTab in_id_arg, const Ref<Texture2D> &in_icon);
	void _select_main_view(int in_id_arg);

	VBoxContainer *local_projects_vb = nullptr;

	EditorAbout *about_dialog = nullptr;

	void _show_about();
	void _open_guide();
	void _project_list_menu_option(int in_option);

	AcceptDialog *error_dialog = nullptr;

	void _show_error(const String &in_message, const Size2 &in_min_size = Size2());
	void _dim_window();

	// Quick settings.

	QuickSettingsDialog *quick_settings_dialog = nullptr;

	void _show_quick_settings();
	void _restart_confirmed();

	// Project list.

	VBoxContainer *empty_list_placeholder = nullptr;
	RichTextLabel *empty_list_message = nullptr;
	Button *empty_list_create_project = nullptr;
	Button *empty_list_import_project = nullptr;

	void _update_list_placeholder();

	ProjectList *project_list = nullptr;
	bool initialized = false;

	LineEdit *search_box = nullptr;
	Label *loading_label = nullptr;
	Label *sort_label = nullptr;
	OptionButton *filter_option = nullptr;
	PanelContainer *project_list_panel = nullptr;

	Button *create_btn = nullptr;
	Button *import_btn = nullptr;
	Button *scan_btn = nullptr;
	Button *open_btn = nullptr;
	Button *open_options_btn = nullptr;
	Button *run_btn = nullptr;
	Button *rename_btn = nullptr;
	Button *duplicate_btn = nullptr;
	Button *manage_tags_btn = nullptr;
	Button *erase_btn = nullptr;
	Button *erase_missing_btn = nullptr;

	HBoxContainer *open_btn_container = nullptr;
	PopupMenu *open_options_popup = nullptr;

	EditorFileDialog *scan_dir = nullptr;

	ConfirmationDialog *erase_ask = nullptr;
	Label *erase_ask_label = nullptr;
	// Comment out for now until we have a better warning system to
	// ensure users delete their project only.
	//CheckBox *delete_project_contents = nullptr;
	ConfirmationDialog *erase_missing_ask = nullptr;
	ConfirmationDialog *multi_open_ask = nullptr;
	ConfirmationDialog *multi_run_ask = nullptr;
	ConfirmationDialog *open_recovery_mode_ask = nullptr;

	ProjectDialog *project_dialog = nullptr;
	NewProjectPage *new_project_page = nullptr;

	void _scan_projects();
	void _run_project();
	void _run_project_confirm();
	void _open_selected_projects();
	void _open_selected_projects_with_migration();
	void _open_selected_projects_check_warnings();
	void _open_selected_projects_check_recovery_mode();

	void _install_project(const String &in_zip_path, const String &in_title);
	void _import_project();
	void _new_project();
	void _new_project_closed();
	void _connect_form(ProjectForm *in_form);
	void _rename_project();
	void _duplicate_project();
	void _duplicate_project_with_action(PostDuplicateAction in_action_arg);
	void _show_project_in_file_manager();
	void _erase_project();
	void _erase_missing_projects();
	void _erase_project_confirm();
	void _erase_missing_projects_confirm();
	void _update_project_buttons();
	void _open_options_popup();
	void _open_recovery_mode_ask(bool manual = false);

	void _on_project_created(const String &dir, bool edit);
	void _on_project_duplicated(const String &in_original_path, const String &in_duplicate_path, bool in_edit);
	void _on_projects_updated();
	void _on_open_options_selected(int in_option);
	void _on_recovery_mode_popup_open_normal();
	void _on_recovery_mode_popup_open_recovery();

	void _on_order_option_changed(int in_idx_arg);
	void _on_search_term_changed(const String &in_term);
	void _on_search_term_submitted(const String &in_text);

	// Project tag management.

	HashSet<String> tag_set;
	PackedStringArray current_project_tags;
	PackedStringArray forbidden_tag_characters{ "/", "\\", "-" };

	ConfirmationDialog *tag_manage_dialog = nullptr;
	HFlowContainer *project_tags = nullptr;
	HFlowContainer *all_tags = nullptr;
	Label *tag_edit_error = nullptr;

	Button *create_tag_btn = nullptr;
	ConfirmationDialog *create_tag_dialog = nullptr;
	LineEdit *new_tag_name = nullptr;
	Label *tag_error = nullptr;

	void _manage_project_tags();
	void _add_project_tag(const String &in_tag);
	void _delete_project_tag(const String &in_tag);
	void _apply_project_tags();
	void _set_new_tag_name(const String in_name_arg);
	void _create_new_tag();

	// Project migration.

	ConfirmationDialog *ask_update_settings = nullptr;
	VBoxContainer *ask_update_vb = nullptr;
	Label *ask_update_label = nullptr;
	CheckBox *ask_update_backup = nullptr;
	CheckBox *ask_upgrade_tool = nullptr;

	bool open_in_recovery_mode = false;
	bool open_in_verbose_mode = false;

	// Input and I/O.

	virtual void shortcut_input(const Ref<InputEvent> &in_ev) override;

	void _files_dropped(PackedStringArray in_files_arg);

protected:
	void _notification(int in_what);

public:
	static ProjectManager *get_singleton() { return singleton; }

	static constexpr int DEFAULT_WINDOW_WIDTH = 1152;
	static constexpr int DEFAULT_WINDOW_HEIGHT = 800;

	// Project list.

	bool is_initialized() const { return initialized; }
	LineEdit *get_search_box();

	// Project tag management.

	void add_new_tag(const String &in_tag);

	// Theme.
	Ref<Theme> get_theme() const { return theme; }

	ProjectManager();
	~ProjectManager();
};

/**************************************************************************/
/*  project_manager.h                                                     */

#pragma once

#include "scene/ui/dialogs.h"
#include "scene/ui/scroll_container.h"

class CheckBox;
class EditorAbout;
class EditorFileDialog;
class EditorTitleBar;
class Entity;
class HBoxContainer;
class HFlowContainer;
class LineEdit;
class MarginContainer;
class MenuButton;
class NewProjectPage;
class OptionButton;
class ProjectClone;
class ProjectDialog;
class ProjectForm;
class ProjectList;
class ProjectListItemControl;
class QuickSettingsDialog;
class TextureRect;
class VBoxContainer;

class ProjectManager : public Control {
	ORBLIT_CLASS(ProjectManager, Control);

	static ProjectManager *singleton;

	// Startup and theme: project_manager.cpp.
	Ref<Theme> theme;
	HashMap<String, Ref<Texture2D>> icon_type_cache;
	bool initialized = false;

	static Ref<Texture2D> _file_dialog_get_icon(const String &in_path);
	static Ref<Texture2D> _file_dialog_get_thumbnail(const String &in_path);
	void _prepare_editor_services();
	void _build_theme();
	void _build_icon_type_cache(const Ref<Theme> &in_theme);
	void _load_projects();
	void _extend_to_title();
	void _on_enter_stage();
	void _on_start();
	void _on_translation_changed();
	void _on_editor_settings_changed();
	void _update_size_limits();
	void _update_theme(bool in_skip_creation = false);
	void _apply_theme_to_controls();
	void _dim_window();

	// The window layout: project_manager_layout.cpp.
	// The picture is shown only when the window is wide enough for it and the project list together.
	static constexpr int ART_MIN_WINDOW_WIDTH = 960;
	static constexpr int MIN_TITLE_CLEARANCE = 14;
	static constexpr int COLUMN_MARGIN = 44;
	static constexpr float ART_SHARE = 46;
	static constexpr float START_SHARE = 54;

	enum MoreItem {
		MORE_SCAN,
		MORE_REMOVE_MISSING,
		MORE_ABOUT,
	};

	Panel *background_panel = nullptr;
	MarginContainer *root_container = nullptr;
	HBoxContainer *body = nullptr;
	Control *art = nullptr;
	// Holds the New project page below the title bar while it is open.
	VBoxContainer *new_project_holder = nullptr;
	NewProjectPage *new_project_page = nullptr;

	EditorTitleBar *title_bar = nullptr;
	Control *left_menu_spacer = nullptr;
	Control *right_menu_spacer = nullptr;
	// Each column keeps its first row clear of the title bar and the window buttons.
	Vector<Control *> title_clearances;

	Button *title_bar_logo = nullptr;
	Label *page_heading = nullptr;
	Label *loading_label = nullptr;
	Button *new_project_button = nullptr;
	Button *open_project_button = nullptr;
	Button *clone_project_button = nullptr;
	HBoxContainer *filter_row = nullptr;
	LineEdit *search_box = nullptr;
	OptionButton *filter_option = nullptr;
	MenuButton *more_button = nullptr;
	ProjectList *project_list = nullptr;
	VBoxContainer *empty_list_placeholder = nullptr;
	TextureRect *empty_list_icon = nullptr;
	Button *empty_list_create_project = nullptr;
	Button *empty_list_open_sample = nullptr;
	Button *learn_button = nullptr;
	Button *quick_settings_button = nullptr;

	void _build_window(bool in_can_expand);
	void _build_new_project_page();
	void _build_title_layer(bool in_can_expand);
	void _build_title_bar(bool in_can_expand, Entity *in_parent);
	void _build_art(Entity *in_parent);
	void _build_start_column(Entity *in_parent);
	void _build_header(Entity *in_parent);
	void _build_filter_row(Entity *in_parent);
	void _build_more_menu(Entity *in_parent);
	void _build_project_list(Entity *in_parent);
	void _build_empty_state(Entity *in_parent);
	void _build_footer(Entity *in_parent);
	Control *_add_title_clearance(Entity *in_parent);
	void _update_compact_mode();
	void _titlebar_resized();

	// Dialogs: project_manager_dialogs.cpp.
	EditorAbout *about_dialog = nullptr;
	AcceptDialog *error_dialog = nullptr;
	QuickSettingsDialog *quick_settings_dialog = nullptr;
	EditorFileDialog *scan_dir = nullptr;
	ConfirmationDialog *erase_missing_ask = nullptr;
	ConfirmationDialog *erase_ask = nullptr;
	Label *erase_ask_label = nullptr;
	ConfirmationDialog *multi_open_ask = nullptr;
	ConfirmationDialog *multi_run_ask = nullptr;
	ConfirmationDialog *open_recovery_mode_ask = nullptr;
	ConfirmationDialog *ask_update_settings = nullptr;
	Label *ask_update_label = nullptr;
	CheckBox *ask_update_backup = nullptr;
	CheckBox *ask_upgrade_tool = nullptr;
	ProjectDialog *project_dialog = nullptr;
	ProjectClone *project_clone = nullptr;

	void _build_dialogs();
	void _build_scan_dialog();
	void _build_list_questions();
	void _build_recovery_question();
	void _build_update_question();
	void _build_project_dialogs();
	void _show_error(const String &in_message, const Size2 &in_min_size = Size2());
	void _show_about();
	void _show_quick_settings();
	void _restart_confirmed();

	// Opening and running: project_manager_open.cpp.
	bool open_in_recovery_mode = false;
	bool open_in_verbose_mode = false;

	void _open_selected_projects_check_recovery_mode();
	void _open_recovery_mode_ask(bool in_manual = false);
	void _answer_recovery_question(bool in_use_recovery);
	void _open_selected_projects_check_warnings();
	void _ask_to_convert(int in_config_version, const String &in_name, const String &in_path);
	void _ask_about_features(const PackedStringArray &in_features, const ProjectListItemControl *in_item);
	void _open_selected_projects_with_migration();
	void _open_selected_projects();
	[[nodiscard]] bool _start_editor(const String &in_path);
	void _run_project();
	void _run_project_confirm();

	// The list and what happens to its projects: project_manager_projects.cpp.
	enum PostDuplicateAction {
		POST_DUPLICATE_ACTION_NONE,
		POST_DUPLICATE_ACTION_OPEN,
	};

	PostDuplicateAction post_duplicate_action = POST_DUPLICATE_ACTION_NONE;

	// The heading and the parts that need projects follow the project count.
	void _update_list_placeholder();
	void _update_more_menu();
	void _on_more_selected(int in_id);
	void _scan_projects();
	void _open_guide();
	void _on_order_option_changed(int in_index);
	void _on_search_term_changed(const String &in_term);
	void _on_search_term_submitted(const String &in_text);
	void _files_dropped(PackedStringArray in_files);
	void _install_dropped_zip(const String &in_file);
	void _add_dropped_folders(const PackedStringArray &in_files);

	void _install_project(const String &in_zip_path, const String &in_title);
	void _import_project();
	void _clone_project();
	void _on_project_cloned(const String &in_path);
	// An empty template id opens the page on its first template.
	void _new_project(const String &in_template_id);
	void _new_project_closed();
	void _connect_form(ProjectForm *in_form);
	void _rename_project();
	void _duplicate_project();
	void _duplicate_project_with_action(PostDuplicateAction in_action);
	void _show_project_in_file_manager();
	void _copy_project_path();
	void _erase_project();
	void _erase_missing_projects();
	void _erase_project_confirm();
	void _erase_missing_projects_confirm();
	void _register_project(const String &in_path);
	void _on_project_created(const String &in_path, bool in_edit);
	void _on_project_duplicated(const String &in_original_path, const String &in_duplicate_path, bool in_edit);
	void _on_projects_updated();

	// Tags: project_manager_tags.cpp.
	HashSet<String> tag_set;
	PackedStringArray current_project_tags;

	ConfirmationDialog *tag_manage_dialog = nullptr;
	HFlowContainer *project_tags = nullptr;
	HFlowContainer *all_tags = nullptr;
	Label *tag_edit_error = nullptr;
	Button *create_tag_btn = nullptr;
	ConfirmationDialog *create_tag_dialog = nullptr;
	LineEdit *new_tag_name = nullptr;
	Label *tag_error = nullptr;

	void _build_tag_manage_dialog();
	void _build_create_tag_dialog();
	void _manage_project_tags();
	void _show_project_tag(const String &in_tag);
	void _add_project_tag(const String &in_tag);
	void _delete_project_tag(const String &in_tag);
	[[nodiscard]] PackedStringArray _get_shown_tags() const;
	void _apply_project_tags();
	void _set_new_tag_name(const String &in_name);
	void _create_new_tag();

	// Keys and the list menu: project_manager_input.cpp.
	virtual void shortcut_input(const Ref<InputEvent> &in_ev) override;
	// True when the selection has a project and every project in it is one the action can use.
	[[nodiscard]] bool _can_act_on_selection(bool in_allow_missing, bool in_single_only) const;
	[[nodiscard]] bool _handle_selection_shortcut(const Ref<InputEvent> &in_ev);
	[[nodiscard]] bool _handle_list_key(const Ref<InputEventKey> &in_key);
	void _register_shortcuts();
	void _project_list_menu_option(int in_option);

protected:
	void _notification(int in_what);

public:
	static constexpr int DEFAULT_WINDOW_WIDTH = 1152;
	static constexpr int DEFAULT_WINDOW_HEIGHT = 800;

	static ProjectManager *get_singleton() { return singleton; }

	bool is_initialized() const { return initialized; }
	LineEdit *get_search_box() { return search_box; }
	Ref<Theme> get_theme() const { return theme; }

	void add_new_tag(const String &in_tag);

	ProjectManager();
	~ProjectManager();
};

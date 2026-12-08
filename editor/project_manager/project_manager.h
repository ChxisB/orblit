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
class QuickSettingsDialog;
class TabContainer;
class TextureRect;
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

	// The picture is shown only when the window is wide enough for it and the project list together.
	static constexpr int ART_MIN_WINDOW_WIDTH = 960;
	static constexpr int MIN_TITLE_CLEARANCE = 14;
	static constexpr int COLUMN_MARGIN = 44;
	static constexpr float ART_SHARE = 46;
	static constexpr float START_SHARE = 54;

	Ref<Theme> theme;

	void _update_size_limits();
	void _update_theme(bool in_skip_creation = false);
	void _titlebar_resized();

	MarginContainer *root_container = nullptr;
	Panel *background_panel = nullptr;
	HBoxContainer *body = nullptr;
	Control *art = nullptr;
	// Holds the New project page below the title bar while it is open.
	VBoxContainer *new_project_holder = nullptr;

	EditorTitleBar *title_bar = nullptr;
	Control *left_menu_spacer = nullptr;
	Control *right_menu_spacer = nullptr;
	Button *title_bar_logo = nullptr;
	Button *quick_settings_button = nullptr;
	Button *learn_button = nullptr;
	// Each column keeps its first row clear of the title bar and the window buttons.
	Vector<Control *> title_clearances;

	Control *_add_title_clearance(Entity *in_parent);
	void _update_compact_mode();
	void _build_title_bar(bool in_can_expand, Entity *in_parent);
	void _build_art(Entity *in_parent);
	void _build_start_column(Entity *in_parent);
	void _build_header(Entity *in_parent);
	void _build_filter_row(Entity *in_parent);
	void _build_project_list(Entity *in_parent);
	void _build_empty_state(Entity *in_parent);
	void _build_footer(Entity *in_parent);
	void _register_shortcuts();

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

	enum MoreItem {
		MORE_SCAN,
		MORE_REMOVE_MISSING,
		MORE_ABOUT,
	};

	Label *page_heading = nullptr;
	HBoxContainer *filter_row = nullptr;
	MenuButton *more_button = nullptr;
	Button *new_project_button = nullptr;
	Button *open_project_button = nullptr;
	Button *clone_project_button = nullptr;

	VBoxContainer *empty_list_placeholder = nullptr;
	TextureRect *empty_list_icon = nullptr;
	Button *empty_list_create_project = nullptr;
	Button *empty_list_open_sample = nullptr;

	// The heading and the parts that need projects follow the project count.
	void _update_list_placeholder();
	void _update_more_menu();
	void _on_more_selected(int in_id_arg);

	ProjectList *project_list = nullptr;
	bool initialized = false;

	LineEdit *search_box = nullptr;
	Label *loading_label = nullptr;
	OptionButton *filter_option = nullptr;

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
	ProjectClone *project_clone = nullptr;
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
	void _clone_project();
	void _on_project_cloned(const String &in_path);
	// An empty template id opens the page on its first template.
	void _new_project(const String &in_template_id);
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
	void _open_recovery_mode_ask(bool manual = false);

	void _on_project_created(const String &dir, bool edit);
	void _on_project_duplicated(const String &in_original_path, const String &in_duplicate_path, bool in_edit);
	void _on_projects_updated();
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

	// True when the selection has a project and every project in it is one the action can use.
	bool _can_act_on_selection(bool in_allow_missing, bool in_single_only) const;
	bool _handle_selection_shortcut(const Ref<InputEvent> &in_ev);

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

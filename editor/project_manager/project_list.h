/**************************************************************************/
/*  project_list.h                                                        */

#pragma once

#include "core/io/config_file.h"
#include "editor/project_manager/project_list_item.h"
#include "editor/project_manager/project_list_item_control.h"
#include "editor/project_manager/project_scan.h"
#include "scene/ui/box_container.h"
#include "scene/ui/scroll_container.h"

class AcceptDialog;
class GridContainer;
class InputEventKey;
class InputEventMouseButton;
class PopupMenu;

// The cards of every known project, two to a row, with their selection and the menu that acts on one.
class ProjectList : public ScrollContainer {
	ORBLIT_CLASS(ProjectList, ScrollContainer)

	friend class ProjectManager;
	friend class ProjectListItemControl;

public:
	using Item = ProjectListItem;

	enum FilterOption {
		EDIT_DATE,
		NAME,
		PATH,
		TAGS,
	};

	enum MenuOption {
		MENU_EDIT,
		MENU_EDIT_VERBOSE,
		MENU_EDIT_RECOVERY,
		MENU_RUN,
		MENU_SHOW_IN_FILE_MANAGER,
		MENU_COPY_PATH,
		MENU_RENAME,
		MENU_MANAGE_TAGS,
		MENU_DUPLICATE,
		MENU_REMOVE,
	};

private:
	String _config_path;
	ConfigFile _config;

	Vector<Item> _projects;

	int _icon_load_index = 0;
	bool project_opening_initiated = false;

	String _search_term;
	FilterOption _order_option = FilterOption::EDIT_DATE;
	HashSet<String> _selected_project_paths;
	String _last_clicked; // Project key

	GridContainer *rows = nullptr;
	PopupMenu *project_context_menu = nullptr;

	ProjectScan scan;
	AcceptDialog *scan_progress = nullptr;

	void _build_scan_progress();
	void _scan_finished();
	void _step_background_work();

	// Loading.

	void _migrate_config();
	void _migrate_setting(const String &in_setting);
	void _reload_items();
	void _update_icons_async();
	void _load_project_icon(int in_index);

	// Cards.

	void _create_project_item_control(int in_index);
	void _update_project_control_translatable_fields(const Item &item);
	[[nodiscard]] int _find_project(const String &in_path) const;
	void _remove_project(int in_index, bool in_update_config);

	// Input.

	void _list_item_input(const Ref<InputEvent> &in_ev, Control *in_card);
	void _handle_click(const Ref<InputEventMouseButton> &in_click, Control *in_card);
	void _select_by_click(const Ref<InputEventMouseButton> &in_click, int in_index);
	void _handle_key(const Ref<InputEventKey> &in_key, Control *in_card);
	void _ask_open();
	void _on_favorite_pressed(Entity *in_card);

	// Menus.

	void _open_menu(const Vector2 &in_at, Control *in_card);
	void _popup_menu(int in_index, const Vector2 &in_screen_position);
	void _build_menu();
	void _menu_option(int in_option);
	void _update_menu_icons();
	void _global_menu_new_window(const Variant &in_tag);
	void _global_menu_open_project(const Variant &in_tag);

	// Selection.

	void _clear_project_selection();
	void _toggle_project(int in_index);
	void _select_project_nocheck(int in_index, bool in_hide_focus = false);
	void _deselect_project_nocheck(int in_index);
	void _select_project_range(int in_from, int in_to);
	[[nodiscard]] LocalVector<int> _get_visible_indices() const;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	static inline const char *SIGNAL_LIST_CHANGED = "list_changed";
	static inline const char *SIGNAL_SELECTION_CHANGED = "selection_changed";
	static inline const char *SIGNAL_PROJECT_ASK_OPEN = "project_ask_open";
	static inline const char *SIGNAL_MENU_OPTION_SELECTED = "menu_option_selected";

	[[nodiscard]] static bool project_feature_looks_like_version(const String &in_feature);
	// Empty for an age of a week or more, which reads better as a date.
	[[nodiscard]] static String describe_age(int64_t in_seconds);

	void save_config();

	// Updates.

	void load_project_list();
	void update_project_list();
	void sort_projects();
	[[nodiscard]] int get_project_count() const;

	void find_projects(const String &in_path);
	void find_projects_multiple(const PackedStringArray &in_paths);

	// Cards.

	void add_project(const String &in_dir_path, bool in_favorite);
	int refresh_project(const String &in_dir_path);
	void ensure_project_visible(int in_index);
	[[nodiscard]] int get_index(const ProjectListItemControl *in_control) const;

	// Selection.

	void select_project(int in_index, bool in_hide_focus = false);
	void deselect_project(int in_index);
	void select_first_visible_project();
	void select_all_visible_projects();
	void deselect_all_visible_projects();
	[[nodiscard]] Vector<Item> get_selected_projects() const;
	[[nodiscard]] const HashSet<String> &get_selected_project_keys() const;
	[[nodiscard]] int get_single_selected_index() const;
	void erase_selected_projects(bool in_delete_project_contents);

	// Missing projects.

	[[nodiscard]] bool is_any_project_missing() const;
	void erase_missing_projects();

	// Sorting and filtering.

	void set_search_term(const String &in_search_term);
	void add_search_tag(const String &in_tag);
	void set_order_option(int in_option, bool in_save);

	// Global menu.

	void update_dock_menu();

	ProjectList();
};

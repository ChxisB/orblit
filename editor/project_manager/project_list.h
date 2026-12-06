/**************************************************************************/
/*  project_list.h                                                        */

#pragma once

#include "core/io/config_file.h"
#include "scene/ui/box_container.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/scroll_container.h"

class AcceptDialog;
class Button;
class HFlowContainer;
class Label;
class PopupMenu;
class ProjectHero;
class ProjectList;
class TextureButton;
class TextureRect;

class ProjectListItemControl : public PanelContainer {
	ORBLIT_CLASS(ProjectListItemControl, PanelContainer)

	VBoxContainer *main_vbox = nullptr;
	TextureButton *favorite_button = nullptr;
	Button *explore_button = nullptr;

	TextureRect *project_icon = nullptr;
	Label *project_title = nullptr;
	Label *project_path = nullptr;
	Label *last_edited_info = nullptr;
	Label *project_version = nullptr;
	TextureRect *project_unsupported_features = nullptr;
	TextureRect *project_different_version = nullptr;
	HFlowContainer *tag_container = nullptr;
	Button *menu_button = nullptr;

	Color favorite_focus_color;

	bool project_is_missing = false;
	bool icon_needs_reload = true;
	bool is_selected = false;
	bool is_focus_hidden = false;
	bool is_hovering = false;
	bool is_favorite = false;

	enum class VersionMatchType {
		PROJECT_USES_SAME,
		PROJECT_USES_OLDER_MAJOR,
		PROJECT_USES_OLDER_MINOR,
		PROJECT_USES_NEWER_MAJOR,
		PROJECT_USES_NEWER_MINOR,
	};

	VersionMatchType version_match_type = VersionMatchType::PROJECT_USES_SAME;

	void _update_favorite_button_focus_color();
	void _favorite_button_pressed();
	void _explore_button_pressed();
	void _request_menu();

	ProjectList *get_list() const;

	void _accessibility_action_open(const Variant &in_data_arg);
	void _accessibility_action_scroll_into_view(const Variant &in_data_arg);
	void _accessibility_action_focus(const Variant &in_data_arg);
	void _accessibility_action_blur(const Variant &in_data_arg);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_project_title(const String &in_title);
	void set_project_path(const String &in_path);
	void set_tags(const PackedStringArray &in_tags, ProjectList *in_parent_list);
	void set_project_icon(const Ref<Texture2D> &in_icon);
	Ref<Texture2D> get_project_icon() const;
	void set_last_edited_info(const String &in_info);
	void set_project_version(const String &in_version_arg);
	void set_unsupported_features(PackedStringArray in_features);

	bool should_load_project_icon() const;
	bool is_older_version() const { return version_match_type == VersionMatchType::PROJECT_USES_OLDER_MAJOR || version_match_type == VersionMatchType::PROJECT_USES_OLDER_MINOR; }
	void set_selected(bool in_selected, bool in_hide_focus = false);

	void set_is_favorite(bool in_favorite);
	void set_is_missing(bool in_missing);
	void set_is_grayed(bool in_grayed);

	ProjectListItemControl();
};

class ProjectList : public ScrollContainer {
	ORBLIT_CLASS(ProjectList, ScrollContainer)

	friend class ProjectManager;
	friend class ProjectListItemControl;

public:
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

	// Can often be passed by copy.
	struct Item {
		String project_name;
		String description;
		String project_version;
		PackedStringArray tags;
		String tag_sort_string;
		String path;
		String icon;
		String main_scene;
		PackedStringArray unsupported_features;
		uint64_t last_edited = 0;
		bool favorite = false;
		bool grayed = false;
		bool missing = false;
		bool recovery_mode = false;
		int version = 0;
		// Passes the search filter. The featured project is listed but sits in the hero, not the grid.
		bool listed = true;

		ProjectListItemControl *control = nullptr;

		Item() {}

		Item(const String &in_name_arg,
				const String &in_description,
				const String &in_project_version,
				const PackedStringArray &in_tags,
				const String &in_path,
				const String &in_icon,
				const String &in_main_scene,
				const PackedStringArray &in_unsupported_features,
				uint64_t in_last_edited,
				bool in_favorite,
				bool in_grayed,
				bool in_missing,
				bool in_recovery_mode,
				int in_version_arg) {
			project_name = in_name_arg;
			description = in_description;
			project_version = in_project_version;
			tags = in_tags;
			path = in_path;
			icon = in_icon;
			main_scene = in_main_scene;
			unsupported_features = in_unsupported_features;
			last_edited = in_last_edited;
			favorite = in_favorite;
			grayed = in_grayed;
			missing = in_missing;
			recovery_mode = in_recovery_mode;
			version = in_version_arg;

			control = nullptr;

			PackedStringArray sorted_tags = tags;
			sorted_tags.sort();
			tag_sort_string = String().join(sorted_tags);
		}

		_FORCE_INLINE_ bool operator==(const Item &l) const {
			return path == l.path;
		}

		String get_last_edited_string() const;
	};

private:
	String _config_path;
	ConfigFile _config;

	Vector<Item> _projects;
	static inline HashMap<String, int> modified_time_cache;

	int _icon_load_index = 0;
	bool project_opening_initiated = false;

	String _search_term;
	FilterOption _order_option = FilterOption::EDIT_DATE;
	HashSet<String> _selected_project_paths;
	String _last_clicked; // Project key

	HFlowContainer *project_list_flow = nullptr;
	ProjectHero *hero = nullptr;
	int _featured_index = -1;
	PopupMenu *project_context_menu = nullptr;

	// Projects scan.

	struct ScanData {
		Thread *thread = nullptr;
		PackedStringArray paths_to_scan;
		List<String> found_projects;
		SafeFlag scan_in_progress;
	};
	ScanData *scan_data = nullptr;
	AcceptDialog *scan_progress = nullptr;

	static void _scan_thread(void *in_scan_data);
	void _scan_finished();

	// Initialization & loading.

	void _migrate_config();

	static Item load_project_data(const String &in_property_key, bool in_favorite);
	void _update_icons_async();
	void _load_project_icon(int in_index);

	// Project list updates.

	static void _scan_folder_recursive(const String &in_path, List<String> *out_projects, const SafeFlag &in_scan_active);

	// Project list items.

	void _create_project_item_control(int in_index);
	void _update_project_control_translatable_fields(const Item &item);
	void _toggle_project(int in_index);
	void _remove_project(int in_index, bool in_update_settings);

	void _list_item_input(const Ref<InputEvent> &in_ev, Control *in_hb);
	void _on_favorite_pressed(Entity *in_hb);
	void _on_explore_pressed(const String &in_path);

	int _find_featured_index() const;
	void _update_hero();
	void _open_featured();
	void _open_featured_menu(const Vector2 &in_screen_position);

	void _open_menu(const Vector2 &in_at, Control *in_hb);
	void _popup_menu(int in_index, const Vector2 &in_screen_position);
	void _menu_option(int in_option);
	void _update_menu_icons();

	// Project list selection.

	void _clear_project_selection();
	void _select_project_nocheck(int in_index, bool in_hide_focus = false);
	void _deselect_project_nocheck(int in_index);
	void _select_project_range(int in_begin, int in_end_arg);

	// Global menu integration.

	void _global_menu_new_window(const Variant &in_tag);
	void _global_menu_open_project(const Variant &in_tag);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	static inline const char *SIGNAL_LIST_CHANGED = "list_changed";
	static inline const char *SIGNAL_SELECTION_CHANGED = "selection_changed";
	static inline const char *SIGNAL_PROJECT_ASK_OPEN = "project_ask_open";
	static inline const char *SIGNAL_MENU_OPTION_SELECTED = "menu_option_selected";

	static bool project_feature_looks_like_version(const String &in_feature);

	// Initialization & loading.

	void save_config();

	// Project list updates.

	void load_project_list();
	void update_project_list();
	void sort_projects();
	int get_project_count() const;

	void find_projects(const String &in_path);
	void find_projects_multiple(const PackedStringArray &in_paths);

	// Project list items.

	void add_project(const String &dir_path, bool favorite);
	int refresh_project(const String &dir_path);
	void ensure_project_visible(int in_index);
	int get_index(const ProjectListItemControl *in_control) const;

	// Project list selection.

	void select_project(int in_index, bool in_hide_focus = false);
	void deselect_project(int in_index);
	void select_first_visible_project();
	void select_all_visible_projects();
	void deselect_all_visible_projects();
	Vector<Item> get_selected_projects() const;
	const HashSet<String> &get_selected_project_keys() const;
	int get_single_selected_index() const;
	void erase_selected_projects(bool in_delete_project_contents);

	// Missing projects.

	bool is_any_project_missing() const;
	void erase_missing_projects();

	// Project list sorting and filtering.

	void set_search_term(String in_search_term);
	void add_search_tag(const String &in_tag);
	void set_order_option(int in_option, bool in_save);

	// Global menu integration.

	void update_dock_menu();

	ProjectList();
};

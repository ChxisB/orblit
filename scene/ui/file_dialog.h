/**************************************************************************/
/*  file_dialog.h                                                         */

#pragma once

#include "scene/property_list_helper.h"
#include "scene/ui/dialogs.h"

class ButtonGroup;
class DirAccess;
class FlowContainer;
class GridContainer;
class HBoxContainer;
class ItemList;
class LineEdit;
class MenuButton;
class OptionButton;
class PopupMenu;
class VBoxContainer;
class VSeparator;

class FileDialog : public ConfirmationDialog {
	ORBLIT_CLASS(FileDialog, ConfirmationDialog);

	inline static constexpr int MAX_RECENTS = 20;

	struct Option {
		String name;
		Vector<String> values;
		int default_idx = 0;
	};

	// One row of the listing before it is shown.
	struct Entry {
		String name;
		String pattern; // The filter pattern that a file matched.
		String type_key;
		uint64_t modified_time = 0;
		bool bundle = false;

		struct ByName {
			bool operator()(const Entry &in_a, const Entry &in_b) const { return FileNoCaseComparator()(in_a.name, in_b.name); }
		};
		struct ByType {
			bool operator()(const Entry &in_a, const Entry &in_b) const { return FileNoCaseComparator()(in_a.type_key, in_b.type_key); }
		};
		struct NewestFirst {
			bool operator()(const Entry &in_a, const Entry &in_b) const { return in_a.modified_time > in_b.modified_time; }
		};
	};

	// What a listing has to pass, worked out once for each refresh.
	struct ListingRules {
		String folder;
		String name_filter; // Lower case.
		LocalVector<String> patterns;

		bool allows_name(const String &in_name) const { return name_filter.is_empty() || in_name.to_lower().contains(name_filter); }
	};

	// The filters behind one entry of the filter list. Empty for "All Files" and for no entry.
	struct FilterRange {
		int first = 0;
		int count = 0;
	};

	enum class FileSortOption {
		NAME,
		NAME_REVERSE,
		TYPE,
		TYPE_REVERSE,
		MODIFIED_TIME,
		MODIFIED_TIME_REVERSE,
		MAX
	};

public:
	enum Access {
		ACCESS_RESOURCES,
		ACCESS_USERDATA,
		ACCESS_FILESYSTEM,
	};

	enum FileMode {
		FILE_MODE_OPEN_FILE,
		FILE_MODE_OPEN_FILES,
		FILE_MODE_OPEN_DIR,
		FILE_MODE_OPEN_ANY,
		FILE_MODE_SAVE_FILE,
	};

	enum DisplayMode {
		DISPLAY_THUMBNAILS,
		DISPLAY_LIST,
		DISPLAY_MAX
	};

	enum ItemMenu {
		ITEM_MENU_COPY_PATH,
		ITEM_MENU_DELETE,
		ITEM_MENU_REFRESH,
		ITEM_MENU_NEW_FOLDER,
		ITEM_MENU_SHOW_IN_EXPLORER,
		ITEM_MENU_SHOW_BUNDLE_CONTENT,
		// Not in the menu, only for shortcuts.
		ITEM_MENU_GO_UP,
		ITEM_MENU_TOGGLE_HIDDEN,
		ITEM_MENU_FIND,
		ITEM_MENU_FOCUS_PATH,
	};

	enum Customization {
		CUSTOMIZATION_HIDDEN_FILES,
		CUSTOMIZATION_CREATE_FOLDER,
		CUSTOMIZATION_FILE_FILTER,
		CUSTOMIZATION_FILE_SORT,
		CUSTOMIZATION_FAVORITES,
		CUSTOMIZATION_RECENT,
		CUSTOMIZATION_LAYOUT,
		CUSTOMIZATION_OVERWRITE_WARNING,
		CUSTOMIZATION_DELETE,
		CUSTOMIZATION_NAVIGATION_BUTTONS,
		CUSTOMIZATION_DRIVE_SELECTOR,
		CUSTOMIZATION_FILTERS,
		CUSTOMIZATION_MAX
	};

	typedef void (*RegisterFunc)(FileDialog *);

	inline static Callable get_icon_callback;
	inline static Callable get_thumbnail_callback;

	inline static RegisterFunc register_func = nullptr;
	inline static RegisterFunc unregister_func = nullptr;

private:
	static inline PropertyListHelper base_property_helper;
	PropertyListHelper property_helper;

	inline static bool default_show_hidden_files = false;
	static inline DisplayMode default_display_mode = DISPLAY_THUMBNAILS;
	bool show_hidden_files = false;
	bool use_native_dialog = false;
	bool can_create_folders = true;
	bool customization_flags[CUSTOMIZATION_MAX]; // Initialized to true in the constructor.

	HashMap<ItemMenu, Ref<Shortcut>> action_shortcuts;

	inline static LocalVector<String> global_favorites;
	inline static LocalVector<String> global_recents;

	Access access = ACCESS_RESOURCES;
	FileMode mode = FILE_MODE_SAVE_FILE;
	DisplayMode display_mode = DISPLAY_THUMBNAILS;
	FileSortOption file_sort = FileSortOption::NAME;

	Vector<String> filters;
	Vector<String> processed_filters;

	Vector<Option> options;
	Dictionary selected_options;
	bool options_dirty = false;

	String file_name_filter;
	bool show_filename_filter = false;

	Vector<String> local_history;
	int local_history_pos = 0;

	String root_subfolder;
	String root_prefix;
	String full_dir;

	bool is_invalidating = false;
	bool ensure_visible_after_invalidating = false;

	VBoxContainer *main_vbox = nullptr;

	Button *dir_prev = nullptr;
	Button *dir_next = nullptr;
	Button *dir_up = nullptr;

	HBoxContainer *drives_container = nullptr;
	MenuButton *drives = nullptr;
	int selected_drive = 0;
	LineEdit *directory_edit = nullptr;
	HBoxContainer *shortcuts_container = nullptr;

	Button *refresh_button = nullptr;
	Button *favorite_button = nullptr;
	HBoxContainer *make_dir_container = nullptr;
	Button *make_dir_button = nullptr;

	Button *show_hidden = nullptr;
	VSeparator *show_hidden_separator = nullptr;
	HBoxContainer *layout_container = nullptr;
	VSeparator *layout_separator = nullptr;
	Button *thumbnail_mode_button = nullptr;
	Button *list_mode_button = nullptr;
	Button *show_filename_filter_button = nullptr;
	MenuButton *file_sort_button = nullptr;

	VBoxContainer *favorite_vbox = nullptr;
	Button *fav_up_button = nullptr;
	Button *fav_down_button = nullptr;
	ItemList *favorite_list = nullptr;
	VBoxContainer *recent_vbox = nullptr;
	ItemList *recent_list = nullptr;

	ItemList *file_list = nullptr;
	Label *message = nullptr;
	PopupMenu *item_menu = nullptr;

	HBoxContainer *filename_filter_box = nullptr;
	LineEdit *filename_filter = nullptr;

	HBoxContainer *file_box = nullptr;
	LineEdit *filename_edit = nullptr;
	OptionButton *filter = nullptr;

	FlowContainer *flow_checkbox_options = nullptr;
	GridContainer *grid_select_options = nullptr;

	ConfirmationDialog *delete_dialog = nullptr;
	ConfirmationDialog *make_dir_dialog = nullptr;
	LineEdit *new_dir_name = nullptr;
	AcceptDialog *mkdirerr = nullptr;
	AcceptDialog *exterr = nullptr;
	ConfirmationDialog *confirm_save = nullptr;

	struct ThemeCache {
		int thumbnail_size = 64;

		Ref<Texture2D> parent_folder;
		Ref<Texture2D> forward_folder;
		Ref<Texture2D> back_folder;
		Ref<Texture2D> reload;
		Ref<Texture2D> toggle_hidden;
		Ref<Texture2D> toggle_filename_filter;
		Ref<Texture2D> thumbnail_mode;
		Ref<Texture2D> list_mode;
		Ref<Texture2D> folder;
		Ref<Texture2D> file;
		Ref<Texture2D> create_folder;
		Ref<Texture2D> sort;
		Ref<Texture2D> favorite;
		Ref<Texture2D> favorite_up;
		Ref<Texture2D> favorite_down;
		Ref<Texture2D> file_thumbnail;
		Ref<Texture2D> folder_thumbnail;

		Ref<Texture2D> menu_copy_path;
		Ref<Texture2D> menu_delete;
		Ref<Texture2D> menu_refresh;
		Ref<Texture2D> menu_new_folder;
		Ref<Texture2D> menu_show_in_file_manager;
		Ref<Texture2D> menu_open_bundle;

		Color folder_icon_color;
		Color file_icon_color;
		Color file_disabled_color;

		Color icon_normal_color;
		Color icon_hover_color;
		Color icon_focus_color;
		Color icon_pressed_color;
	} theme_cache;

	void update_dir();
	void update_file_name();
	void update_file_list();
	void update_filename_filter();
	void update_filename_filter_gui();
	void update_filters();
	void update_customization();

	// Construction.
	void _bind_shortcuts();
	void _build_top_toolbar();
	void _build_navigation(HBoxContainer *in_toolbar);
	void _build_path_field(HBoxContainer *in_toolbar);
	void _build_folder_buttons(HBoxContainer *in_toolbar);
	void _build_sidebar(Control *in_split);
	void _build_favorites(Control *in_sidebar);
	void _build_recents(Control *in_sidebar);
	void _build_file_panel(Control *in_split);
	void _build_view_toolbar(VBoxContainer *in_panel);
	void _build_layout_buttons();
	Button *_add_layout_button(const String &in_tooltip, const Ref<ButtonGroup> &in_group, DisplayMode in_mode);
	void _build_sort_button(HBoxContainer *in_toolbar);
	void _build_file_list(VBoxContainer *in_panel);
	void _build_name_filter(VBoxContainer *in_panel);
	void _build_file_name_row(VBoxContainer *in_panel);
	void _build_option_area();
	void _build_popups();
	AcceptDialog *_add_alert(const String &in_text);

	// Appearance.
	void _apply_theme();
	void _update_history_icons();
	void _set_toolbar_icon(Button *in_button, const Ref<Texture2D> &in_icon);
	void _update_make_dir_visible();
	void _apply_mode_ok_text();
	String _get_mode_title() const;

	// Native dialog.
	void _native_popup();
	void _switch_to_native_popup();
	String _get_native_root() const;
	DisplaySystemEnums::WindowID _get_native_parent_id() const;
	void _native_dialog_cb(bool in_ok, const Vector<String> &in_files, int in_filter);
	void _native_dialog_cb_with_options(bool in_ok, const Vector<String> &in_files, int in_filter, const Dictionary &in_selected_options);
	void _accept_native_path(String in_path, int in_option);

	// Filters.
	FilterRange _get_filter_range(int in_option) const;
	LocalVector<String> _get_patterns(const FilterRange &in_range) const;
	bool _try_fit_to_filter(String &r_path, int in_option);
	void _add_all_recognized_filter();
	void _add_single_filter(const String &in_filter);
	void _filter_selected(int);
	void _filename_filter_changed();
	void _filename_filter_selected();

	// Listing.
	void _apply_list_layout();
	void _read_folder(LocalVector<String> &r_folders, LocalVector<String> &r_files);
	void _add_folder_rows(const LocalVector<String> &in_names, const ListingRules &in_rules);
	void _add_folder_row(const Entry &in_entry, const String &in_path);
	void _add_file_rows(const LocalVector<String> &in_names, const ListingRules &in_rules);
	void _add_file_row(const Entry &in_entry, const String &in_path);
	bool _is_sorting_by_time() const;
	void _sort_folders(LocalVector<Entry> &r_entries) const;
	void _sort_files(LocalVector<Entry> &r_entries) const;
	void _sort_option_selected(int in_option);
	void _invalidate();

	// Selection and confirming.
	int _get_selected_file_idx() const;
	String _get_item_path(int in_idx_arg) const;
	String _get_chosen_folder() const;
	bool _is_choice_blocked() const;
	void _focus_file_text();
	void _file_list_multi_selected(int in_item, bool in_selected);
	void _file_list_selected(int in_item);
	void _file_list_item_activated(int in_item);
	void _file_list_select_first();
	void _action_pressed();
	void _save_typed_path(const String &in_typed, String in_path);
	void _confirm_choice(const StringName &in_signal, const Variant &in_choice);
	void _save_confirm_pressed();
	void _cancel_pressed();

	// Menu of the file list.
	void _empty_clicked(const Vector2 &in_pos_arg, MouseButton in_button);
	void _item_clicked(int in_item, const Vector2 &in_pos_arg, MouseButton in_button);
	void _popup_menu(const Vector2 &in_pos_arg, int in_for_item);
	void _add_menu_item(const String &in_label, ItemMenu in_action, const Ref<Texture2D> &in_icon);
	void _add_row_menu_items();
	void _add_folder_menu_items();
	void _add_file_manager_menu_items(int in_row);
	void _show_in_file_manager(int in_row);
	void _open_package(int in_row);
	void _delete_confirm();
	void _make_dir();
	void _make_dir_confirm();

	// Navigation.
	void _select_drive(int in_idx_arg);
	void _dir_submitted(String in_dir_arg);
	void _enter_folder(const String &in_folder);
	void _change_dir(const String &in_new_dir);
	void _leave_removed_folder();
	void _go_up();
	void _go_back();
	void _go_forward();
	void _show_history_entry(int in_position);
	void _update_history_buttons();
	void _push_history();
	void _update_drives(bool in_select = true);
	HashMap<int, String> _get_reachable_drives();
	void _place_drive_button();
	void _add_drive_item(int in_drive, const String &in_path);
	void _show_current_drive();
	void _add_network_drive();

	// Favorite and recent folders.
	bool _is_reachable(const String &in_folder) const;
	bool _path_matches_access(const String &in_path) const;
	void _drop_missing_folders(LocalVector<String> &r_folders);
	void _add_folder_shortcut(ItemList *in_list, const String &in_folder);
	void _mark_current_favorite(const String &in_folder);
	void _favorite_selected(int in_item);
	void _favorite_pressed();
	void _favorite_move_up();
	void _favorite_move_down();
	void _swap_favorite_rows(int in_first, int in_second);
	void _update_favorite_list();
	void _update_fav_buttons();
	void _recent_selected(int in_item);
	void _save_to_recent();
	void _update_recent_list();

	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

	// Extra options shown under the file list.
	TypedArray<Dictionary> _get_options() const;
	void _update_option_controls();
	void _add_checkbox_option(const Option &in_option);
	void _add_choice_option(const Option &in_option);
	int _wrap_option_index(int in_option) const;
	void _options_changed();
	void _option_changed_checkbox_toggled(bool in_pressed, const String &in_name_arg);
	void _option_changed_item_selected(int in_idx_arg, const String &in_name_arg);

	virtual void _post_popup() override;

protected:
	Ref<DirAccess> dir_access;

	bool favorites_changed = false;
	bool recents_changed = false;

	bool _can_use_native_popup() const;
	virtual void _item_menu_id_pressed(int in_option);
	virtual void _dir_contents_changed() {}

	virtual bool _should_use_native_popup() const;
	virtual bool _should_hide_file(const String &in_file) const { return false; }
	virtual Color _get_folder_color(const String &in_path) const { return theme_cache.folder_icon_color; }
	virtual Vector2i _get_list_mode_icon_size() const;

	virtual void _popup_base(const Rect2i &in_screen_rect = Rect2i()) override;
	void _clear_changed_status();

	void _validate_property(PropertyInfo &in_property) const;
	void _notification(int in_what);
	bool _set(const StringName &in_name_arg, const Variant &in_value) { return property_helper.property_set_value(in_name_arg, in_value); }
	bool _get(const StringName &in_name_arg, Variant &out_ret) const { return property_helper.property_get_value(in_name_arg, out_ret); }
	void _get_property_list(List<PropertyInfo> *in_list_arg) const { property_helper.get_property_list(in_list_arg); }
	bool _property_can_revert(const StringName &in_name_arg) const { return property_helper.property_can_revert(in_name_arg); }
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const { return property_helper.property_get_revert(in_name_arg, out_property); }

	static void register_members();

public:
	virtual void set_visible(bool in_visible) override;

	void popup_file_dialog();
	void clear_filters();
	void add_filter(const String &in_filter, const String &in_description = "", const String &in_mime = "");
	void set_filters(const Vector<String> &in_filters);
	Vector<String> get_filters() const;
	void clear_filename_filter();
	void set_filename_filter(const String &in_filename_filter);
	String get_filename_filter() const;

	Vector<String> get_selected_files() const;

	String get_current_dir() const;
	String get_current_file() const;
	String get_current_path() const;
	void set_current_dir(const String &in_dir_arg);
	void set_current_file(const String &in_file);
	void set_current_path(const String &in_path);

	String get_option_name(int in_option) const;
	Vector<String> get_option_values(int in_option) const;
	int get_option_default(int in_option) const;
	void set_option_name(int in_option, const String &in_name_arg);
	void set_option_values(int in_option, const Vector<String> &in_values_arg);
	void set_option_default(int in_option, int in_index);

	void add_option(const String &in_name_arg, const Vector<String> &in_values_arg, int in_index);

	void set_option_count(int in_count);
	int get_option_count() const;

	Dictionary get_selected_options() const;

	void set_root_subfolder(const String &in_root);
	String get_root_subfolder() const;

	void set_use_native_dialog(bool in_native);
	bool get_use_native_dialog() const;

	void set_file_mode(FileMode in_mode);
	FileMode get_file_mode() const;

	void set_display_mode(DisplayMode in_mode);
	DisplayMode get_display_mode() const;

	static void set_favorite_list(const PackedStringArray &in_favorites);
	static PackedStringArray get_favorite_list();

	static void set_recent_list(const PackedStringArray &in_recents);
	static PackedStringArray get_recent_list();

	void set_customization_flag_enabled(Customization p_flag, bool in_enabled);
	bool is_customization_flag_enabled(Customization p_flag) const;

	VBoxContainer *get_vbox() { return main_vbox; }
	LineEdit *get_line_edit() { return filename_edit; }
	ItemList *get_file_item_list() { return file_list; }

	void set_access(Access in_access);
	Access get_access() const;

	void set_show_hidden_files(bool in_show);
	bool is_showing_hidden_files() const;
	void set_show_filename_filter(bool in_show);
	bool get_show_filename_filter() const;

	static void set_default_show_hidden_files(bool in_show);
	static void set_default_display_mode(DisplayMode in_mode);

	static void set_get_icon_callback(const Callable &in_callback);
	static void set_get_thumbnail_callback(const Callable &in_callback);

	void invalidate();

	void deselect_all();

	FileDialog();
	~FileDialog();
};

DECLARE_VARIANT_ENUM(FileDialog::FileMode);
DECLARE_VARIANT_ENUM(FileDialog::Access);
DECLARE_VARIANT_ENUM(FileDialog::DisplayMode);
DECLARE_VARIANT_ENUM(FileDialog::Customization);

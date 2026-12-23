/**************************************************************************/
/*  filesystem_dock.h                                                     */

#pragma once

#include "editor/docks/editor_dock.h"
#include "editor/file_system/dependency_editor.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/file_info.h"
#include "editor/script/script_create_dialog.h"
#include "editor/script/script_editor_plugin.h"
#include "scene/ui/box_container.h"
#include "scene/ui/control.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/item_list.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tree.h"

class AcceptDialog;
class CreateDialog;
class DependencyEditor;
class DependencyEditorOwners;
class DependencyRemoveDialog;
class EditorDirDialog;
class FileSystemBreadcrumbs;
class FileSystemFoot;
class HBoxContainer;
class LineEdit;
class ProgressBar;
class SceneCreateDialog;
class ShaderCreateDialog;
class Timer;
class DirectoryCreateDialog;
class EditorResourceTooltipPlugin;
class VBoxContainer;

class FileSystemTree : public Tree {
	virtual Control *make_custom_tooltip(const String &in_text) const override;

protected:
	virtual int _get_row_tail_width(const TreeItem *in_item) const override;
	virtual void _draw_row_tail(const TreeItem *in_item, const RID &in_canvas_item, const Rect2 &in_row) const override;

public:
	static void set_file_count(TreeItem *in_item, int in_count);
	// Empty when the folder holds no files of its own.
	[[nodiscard]] static String get_count_text(const TreeItem *in_item);
};

class FileSystemList : public ItemList {
	ORBLIT_CLASS(FileSystemList, ItemList);

	bool popup_edit_committed = true;
	VBoxContainer *popup_editor_vb = nullptr;
	Popup *popup_editor = nullptr;
	LineEdit *line_editor = nullptr;

	virtual Control *make_custom_tooltip(const String &in_text) const override;
	void _line_editor_submit(const String &in_text);
	void _text_editor_popup_modal_close();
	void _draw_name_pill(const ItemTile &in_tile);

protected:
	static void register_members();
	virtual void _draw_tile_backdrop(const ItemTile &in_tile) override;
	virtual void _draw_tile_badge(const ItemTile &in_tile, const Ref<Texture2D> &in_tag, const Rect2 &in_default) override;

public:
	bool edit_selected();
	String get_edit_text();

	FileSystemList();
};

class FileSystemDock : public EditorDock {
	ORBLIT_CLASS(FileSystemDock, EditorDock);

public:
	enum FileListDisplayMode {
		FILE_LIST_DISPLAY_THUMBNAILS,
		FILE_LIST_DISPLAY_LIST
	};

	enum DisplayMode {
		DISPLAY_MODE_TREE_ONLY,
		DISPLAY_MODE_VSPLIT,
		DISPLAY_MODE_HSPLIT,
	};

	enum Overwrite {
		OVERWRITE_UNDECIDED,
		OVERWRITE_REPLACE,
		OVERWRITE_RENAME,
	};

private:
	enum FileMenu {
		FILE_MENU_OPEN,
		FILE_MENU_INHERIT,
		FILE_MENU_MAIN_SCENE,
		FILE_MENU_INSTANTIATE,
		FILE_MENU_ADD_FAVORITE,
		FILE_MENU_REMOVE_FAVORITE,
		FILE_MENU_SHOW_IN_FILESYSTEM,
		FILE_MENU_DEPENDENCIES,
		FILE_MENU_OWNERS,
		FILE_MENU_MOVE,
		FILE_MENU_RENAME,
		FILE_MENU_REMOVE,
		FILE_MENU_DUPLICATE,
		FILE_MENU_REIMPORT,
		FILE_MENU_NEW,
		FILE_MENU_SHOW_IN_EXPLORER,
		FILE_MENU_OPEN_EXTERNAL,
		FILE_MENU_OPEN_IN_TERMINAL,
		FILE_MENU_DOWNLOAD, // Web editor only
		FILE_MENU_COPY_PATH,
		FILE_MENU_COPY_ABSOLUTE_PATH,
		FILE_MENU_COPY_UID,
		FILE_MENU_EXPAND_ALL,
		FILE_MENU_COLLAPSE_ALL,
		FILE_MENU_NEW_RESOURCE,
		FILE_MENU_NEW_TEXTFILE,
		FILE_MENU_NEW_FOLDER,
		FILE_MENU_NEW_SCRIPT,
		FILE_MENU_NEW_SCENE,
		FILE_MENU_RUN_SCRIPT,
		FILE_MENU_RUN_SCENE,
		FILE_MENU_MAX,
		// Extra shortcuts that don't exist in the menu.
		EXTRA_FOCUS_PATH,
		EXTRA_FOCUS_FILTER,

		CONVERT_BASE_ID = 1000,
	};

	HashMap<String, TreeItem *> folder_map;
	HashMap<String, Color> folder_colors;
	Dictionary assigned_folder_colors;

	FileSortOption file_sort = FileSortOption::FILE_SORT_NAME;

	VBoxContainer *scanning_vb = nullptr;
	ProgressBar *scanning_progress = nullptr;
	SplitContainer *split_box = nullptr;
	MarginContainer *tree_mc = nullptr;
	VBoxContainer *file_list_vb = nullptr;

	int split_box_offset_h = 0;
	int split_box_offset_v = 0;

	HashSet<String> favorites;

	Button *button_toggle_display_mode = nullptr;
	Button *button_file_list_display_mode = nullptr;
	Button *button_hist_next = nullptr;
	Button *button_hist_prev = nullptr;
	Button *button_new = nullptr;
	FileSystemBreadcrumbs *breadcrumbs = nullptr;
	FileSystemFoot *foot = nullptr;
	String project_label;

	HBoxContainer *toolbar_hbc = nullptr;
	HBoxContainer *toolbar2_hbc = nullptr;
	LineEdit *tree_search_box = nullptr;
	MenuButton *tree_button_sort = nullptr;

	HSlider *thumbnail_size_slider = nullptr;

	LineEdit *file_list_search_box = nullptr;
	MenuButton *file_list_button_sort = nullptr;

	PackedStringArray searched_tokens;
	Vector<String> uncollapsed_paths_before_search;

	HBoxContainer *path_hb = nullptr;

	FileListDisplayMode file_list_display_mode;
	DisplayMode display_mode;
	DisplayMode old_display_mode;

	bool horizontal = false;
	bool touches_bottom = false;

	PopupMenu *file_list_popup = nullptr;
	PopupMenu *tree_popup = nullptr;

	DependencyEditor *deps_editor = nullptr;
	DependencyEditorOwners *owners_editor = nullptr;
	DependencyRemoveDialog *remove_dialog = nullptr;

	EditorDirDialog *move_dialog = nullptr;
	DirectoryCreateDialog *make_dir_dialog = nullptr;

	ConfirmationDialog *overwrite_dialog = nullptr;
	ScrollContainer *overwrite_dialog_scroll = nullptr;
	Label *overwrite_dialog_header = nullptr;
	Label *overwrite_dialog_footer = nullptr;
	Label *overwrite_dialog_file_list = nullptr;

	ConfirmationDialog *conversion_dialog = nullptr;
	ConfirmationDialog *move_confirm_dialog = nullptr;
	CheckBox *confirm_before_move_checkbox = nullptr;
	Label *move_confirm_dialog_label = nullptr;

	SceneCreateDialog *make_scene_dialog = nullptr;
	ScriptCreateDialog *make_script_dialog = nullptr;
	ShaderCreateDialog *make_shader_dialog = nullptr;
	CreateDialog *new_resource_dialog = nullptr;

	AcceptDialog *unrecognized_ext_dialog = nullptr;

	String confirm_move_to_dir;
	bool confirm_to_copy = false;

	bool always_show_folders = false;
	int thumbnail_size_setting = 0;
	Timer *thumbnail_debounce_timer = nullptr;

	bool editor_is_dark_icon_and_font = false;

	class FileOrFolder {
	public:
		String path;
		bool is_file = false;

		FileOrFolder() {}
		FileOrFolder(const String &in_path, bool in_is_file) :
				path(in_path),
				is_file(in_is_file) {}
	};
	FileOrFolder to_rename;
	FileOrFolder to_duplicate;
	Vector<FileOrFolder> to_move;
	String to_move_path;
	bool to_move_or_copy = false;

	Vector<String> to_convert;
	int selected_conversion_id = 0;

	Vector<String> history;
	int history_pos;
	int history_max_size;

	String current_path = "res://";
	String select_after_scan;
	String main_scene_path;
	LocalVector<StringName> path_project_settings;

	bool updating_tree = false;
	int tree_update_id;
	FileSystemTree *tree = nullptr;
	FileSystemList *files = nullptr;
	bool import_dock_needs_update = false;
	TreeItem *resources_item = nullptr;
	TreeItem *favorites_item = nullptr;
	Control *had_focus = nullptr;

	bool holding_branch = false;
	Vector<TreeItem *> tree_items_selected_on_drag_begin;
	PackedInt32Array list_items_selected_on_drag_begin;

	LocalVector<Ref<EditorResourceTooltipPlugin>> tooltip_plugins;

	HashSet<String> cached_valid_conversion_targets;

	Vector<String> prev_selection;

	void _update_selection_changed();

	void _tree_mouse_exited();
	void _reselect_items_selected_on_drag_begin(bool reset = false);

	Ref<Texture2D> _get_tree_item_icon(bool in_is_valid, const String &in_file_type, const String &in_icon_path);
	void _create_tree(TreeItem *in_parent, EditorFileSystemDirectory *in_dir_arg, const Vector<String> &in_uncollapsed_paths, const Vector<String> &in_selected_paths);
	void _update_tree(const Vector<String> &in_uncollapsed_paths = Vector<String>(), bool in_uncollapse_root = false, bool in_scroll_to_selected = true, const Vector<String> &in_override_selection = Vector<String>());
	void _navigate_to_path(const String &in_path, bool in_select_in_favorites = false, bool in_grab_focus = false);
	bool _update_filtered_items(TreeItem *in_tree_item = nullptr);
	void _append_favorite_items();

	void _file_list_gui_input(Ref<InputEvent> in_event);
	void _tree_gui_input(Ref<InputEvent> in_event);
	bool _handle_custom_context_callback(Ref<InputEvent> in_event, const PackedStringArray &in_selected);

	HashSet<String> _get_valid_conversions_for_file_paths(const Vector<String> &in_paths);

	void _update_file_list(bool in_keep_selection, const Vector<String> &in_override_selection = Vector<String>());
	void _toggle_file_display();
	void _set_file_display(bool in_active);
	void _fs_changed();

	void _select_file(const String &in_path, bool in_select_in_favorites = false, bool in_navigate = true);
	void _tree_activate_file();
	void _file_list_activate_file(int in_idx_arg);
	void _file_multi_selected(int in_index, bool in_selected);
	void _tree_multi_selected(Object *in_item, int in_column, bool in_selected);

	bool _get_imported_files(const String &in_path, String &out_extension, Vector<String> &out_files_arg) const;
	void _update_import_dock();

	void _get_all_items_in_dir(EditorFileSystemDirectory *in_efsd, Vector<String> &out_files_arg, Vector<String> &out_folders) const;
	void _find_file_owners(EditorFileSystemDirectory *in_efsd, const HashSet<String> &in_renames, HashSet<String> &out_file_owners) const;
	void _try_move_item(const FileOrFolder &in_item, const String &in_new_path, HashMap<String, String> &in_file_renames, HashMap<String, String> &in_folder_renames);
	void _try_duplicate_item(const FileOrFolder &in_item, const String &in_new_path) const;
	void _before_move(HashSet<String> &out_file_owners) const;
	void _update_dependencies_after_move(const HashMap<String, String> &in_renames, const HashSet<String> &in_file_owners) const;
	void _update_resource_paths_after_move(const HashMap<String, String> &in_renames) const;
	void _update_favorites_after_move(const HashMap<String, String> &in_files_renames, const HashMap<String, String> &in_folders_renames) const;
	void _update_project_settings_after_move(const HashMap<String, String> &in_renames, const HashMap<String, String> &in_folders_renames);
	String _get_unique_name(const FileOrFolder &in_entry, const String &in_at_path);

	void _update_folder_colors_setting();

	void _resource_removed(const Ref<Resource> &in_resource);
	void _file_removed(const String &in_file);
	void _folder_removed(const String &in_folder);

	void _resource_created();
	void _script_or_shader_created(const Ref<Resource> &in_resource);
	void _make_scene_confirm();
	void _rename_operation_confirm(bool in_from_tree);
	void _duplicate_operation_confirm(const String &in_path);
	void _move_confirm();
	void _overwrite_dialog_action(bool in_overwrite);
	void _convert_dialog_action();
	Vector<String> _check_existing();
	void _move_operation_confirm(const String &in_to_path, bool in_copy = false, Overwrite in_overwrite = OVERWRITE_UNDECIDED);

	void _tree_rmb_option(int in_option);
	void _file_list_rmb_option(int in_option);
	void _generic_rmb_option_selected(int in_option);
	void _file_option(int in_option, const Vector<String> &in_selected);
	int _get_menu_option_from_key(const Ref<InputEventKey> &in_key);

	void _fw_history();
	void _bw_history();
	void _update_history();
	void _push_to_history();

	void _set_scanning_mode();
	void _rescan();

	void _change_split_mode();
	void _split_dragged(int in_offset_arg);

	void _search_changed(const String &in_text, const Control *in_from);
	bool _matches_all_search_tokens(const String &in_text);

	MenuButton *_create_file_menu_button();
	void _file_sort_popup(int in_id_arg);

	void _folder_color_index_pressed(int in_index, PopupMenu *in_menu);
	void _file_and_folders_fill_popup(PopupMenu *in_popup, const Vector<String> &in_paths, bool in_display_path_dependent_options = true, bool in_show_expand_options = true);
	void _add_create_options(PopupMenu *in_popup, const String &in_base_folder, const String &in_plugin_folder = "res://");
	void _tree_rmb_select(const Vector2 &in_pos_arg, MouseButton in_button);
	void _file_list_item_clicked(int in_item, const Vector2 &in_pos_arg, MouseButton in_mouse_button_index);
	void _file_list_empty_clicked(const Vector2 &in_pos_arg, MouseButton in_mouse_button_index);
	void _tree_empty_click(const Vector2 &in_pos_arg, MouseButton in_button);
	void _tree_empty_selected();
	void _thumbnail_size_changed(float in_value);
	void _thumbnail_size_timeout();

	void _search(EditorFileSystemDirectory *in_path, List<FileInfo> *matches, int in_max_items);

	void _update_path_row();
	void _update_foot();
	void _place_breadcrumbs();
	void _open_new_menu();

	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);
	void _get_drag_target_folder(String &target, bool &target_favorites, const Point2 &in_point, Control *in_from) const;

	void _preview_invalidated(const String &in_path);
	void _file_list_thumbnail_done(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, int in_index, const String &in_filename);
	void _tree_thumbnail_done(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, int in_update_id, ObjectID in_item);
	Ref<Texture2D> _apply_thumbnail_filter(const Ref<Texture2D> &in_thumbnail, const String &in_file_path) const;

	void _update_display_mode(bool in_force = false);

	Vector<String> _tree_get_selected(bool remove_self_inclusion = true, bool in_include_unselected_cursor = false) const;
	Vector<String> _file_list_get_selected() const;
	static Dictionary _get_context_data(const PackedStringArray &in_selected_files);
	static Dictionary _get_context_data_for_create(const String &in_base_dir, bool in_needs_prefix);

	bool _is_file_type_disabled_by_feature_profile(const StringName &in_class);

	void _feature_profile_changed();
	void _project_settings_changed();
	static Vector<String> _remove_self_included_paths(Vector<String> selected_strings);

	void _on_open_editor_settings_file_exts();

private:
	inline static FileSystemDock *singleton = nullptr;

public:
	static FileSystemDock *get_singleton() { return singleton; }
	static DependencyEditorOwners *get_owners_dialog() { return singleton->owners_editor; }

protected:
	void _notification(int in_what);
	static void register_members();

	virtual void update_layout(EditorDock::DockLayout in_layout, int in_slot) override;
	virtual void save_layout_to_config(Ref<ConfigFile> &in_layout, const String &in_section) const override;
	virtual void load_layout_from_config(const Ref<ConfigFile> &in_layout, const String &in_section) override;

public:
	static constexpr double ITEM_COLOR_SCALE = 1.75;
	static constexpr double ITEM_ALPHA_MIN = 0.1;
	static constexpr double ITEM_ALPHA_MAX = 0.15;
	static constexpr double ITEM_BG_DARK_SCALE = 0.3;

	static Color get_dir_icon_color(const String &in_dir_path, const Color &in_default);
	const LocalVector<StringName> &get_path_project_settings() const { return path_project_settings; }

	const HashMap<String, Color> &get_folder_colors() const;
	Dictionary get_assigned_folder_colors() const;

	Vector<String> get_selected_paths() const;
	Vector<String> get_uncollapsed_paths() const;

	String get_current_path() const;
	String get_current_directory() const;
	String get_folder_path_at_mouse_position() const;

	// Selects a path without bringing the dock to the front.
	void select_path(const String &in_path);
	void navigate_to_path(const String &in_path);
	void focus_on_path();
	void focus_on_filter();
	void create_directory(const String &in_path, const String &in_base_dir);

	ScriptCreateDialog *get_script_create_dialog() const;

	void fix_dependencies(const String &in_for_file);
	void update_all();

	int get_h_split_offset() const { return split_box_offset_h; }
	void set_h_split_offset(int in_offset_arg) { split_box_offset_h = in_offset_arg; }
	int get_v_split_offset() const { return split_box_offset_v; }
	void set_v_split_offset(int in_offset_arg) { split_box_offset_v = in_offset_arg; }
	void select_file(const String &in_file);

	void set_display_mode(DisplayMode in_display_mode);
	DisplayMode get_display_mode() const { return display_mode; }

	void set_file_sort(FileSortOption in_file_sort);
	FileSortOption get_file_sort() const { return file_sort; }

	void set_file_list_display_mode(FileListDisplayMode in_mode);
	FileListDisplayMode get_file_list_display_mode() const { return file_list_display_mode; }

	Tree *get_tree_control() { return tree; }
	ItemList *get_list_control() { return files; }

	void add_resource_tooltip_plugin(const Ref<EditorResourceTooltipPlugin> &in_plugin);
	void remove_resource_tooltip_plugin(const Ref<EditorResourceTooltipPlugin> &in_plugin);
	Control *create_tooltip_for_path(const String &in_path) const;

	FileSystemDock();
	~FileSystemDock();
};

DECLARE_VARIANT_ENUM(FileSystemDock::Overwrite);

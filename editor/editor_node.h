/**************************************************************************/
/*  editor_node.h                                                         */

#pragma once

#include "core/containers/safe_refcount.h"
#include "core/object/script_language.h"
#include "core/os/process_id.h"
#include "editor/editor_data.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/settings/editor_folding.h"
#include "systems/display/display_system_enums.h"

typedef void (*EditorNodeInitCallback)();
typedef void (*EditorPluginInitializeCallback)();

#ifndef ANDROID_ENABLED
class AndroidSDKManager;
#endif
#ifdef ANDROID_ENABLED
class TouchActionsPanel;
#endif

// Widgets.
class BoxContainer;
class ColorPicker;
class Control;
class HBoxContainer;
class ImageTexture;
class MenuBar;
class MenuButton;
class OptionButton;
class RichTextLabel;
class SubViewport;
class Timer;
class Translation;
class Tree;
class VBoxContainer;
class VSplitContainer;

// Windows and dialogs.
class AcceptDialog;
class AudioStreamImportSettingsDialog;
class ConfirmationDialog;
class DependencyErrorDialog;
class DynamicFontImportSettingsDialog;
class EditorAbout;
class EditorFileDialog;
class EditorLayoutsDialog;
class EditorQuickOpenDialog;
class EditorSettingsDialog;
class ExportTemplateManager;
class FileDialog;
class OrphanResourcesDialog;
class ProgressDialog;
class ProjectExportDialog;
class SceneImportSettingsDialog;

// Parts of the editor window.
class BackgroundProgress;
class DockSplitContainer;
class EditorBottomPanel;
class EditorCommandPalette;
class EditorDockManager;
class EditorLog;
class EditorMainScreen;
class EditorNativeShaderSourceVisualizer;
class EditorRunBar;
class EditorSceneTabs;
class EditorSwitcher;
class EditorTitleBar;
class FileSystemDock;
class HistoryDock;
class ProjectSettingsEditor;

// Editor services.
class AiEditorHost;
class AudioStreamPreviewGenerator;
class EditorBuildProfileManager;
class EditorExport;
class EditorExportPreset;
class EditorFeatureProfileManager;
class EditorFolding;
class EditorIconManager;
class EditorPluginList;
class EditorResourceConversionPlugin;
class EditorResourcePreview;
class EditorSelectionHistory;
class FBXImporterManager;
class ProjectUpgradeTool;

// A task shown in the modal progress window for as long as this object lives.
struct EditorProgress {
	EditorProgress(const String &in_task, const String &in_label, int in_amount, bool in_can_cancel = false, bool in_force_background = false);
	~EditorProgress();

	bool step(const String &in_state_arg, int in_step_arg = -1, bool in_force_refresh = true);

	bool force_background = false;
	String task;
};

class EditorNode : public Entity {
	ORBLIT_CLASS(EditorNode, Entity);

public:
	// Editor settings store these numbers.
	enum SceneNameCasing {
		SCENE_NAME_CASING_AUTO,
		SCENE_NAME_CASING_PASCAL_CASE,
		SCENE_NAME_CASING_SNAKE_CASE,
		SCENE_NAME_CASING_KEBAB_CASE,
		SCENE_NAME_CASING_CAMEL_CASE,
	};
	enum ActionOnPlay {
		ACTION_ON_PLAY_DO_NOTHING,
		ACTION_ON_PLAY_OPEN_OUTPUT,
		ACTION_ON_PLAY_OPEN_DEBUGGER,
	};
	enum ActionOnStop {
		ACTION_ON_STOP_DO_NOTHING,
		ACTION_ON_STOP_CLOSE_BUTTOM_PANEL,
	};

	// Ids of menu items and of the commands that a confirmation resumes.
	// Grouped by menu and sorted by name.
	enum MenuOptions {
		// File menu.
		SCENE_CLOSE,
		SCENE_CLOSE_ALL,
		SCENE_EXPORT_AS,
		FILE_EXPORT_MESH_LIBRARY,
		SCENE_MULTI_SAVE_AS_SCENE,
		SCENE_NEW_INHERITED_SCENE,
		SCENE_NEW_SCENE,
		SCENE_OPEN_PREV,
		SCENE_OPEN_RECENT,
		SCENE_OPEN_SCENE,
		SCENE_QUIT,
		SCENE_RELOAD_SAVED_SCENE,
		SCENE_SAVE_ALL_SCENES,
		SCENE_SAVE_AS_SCENE,
		SCENE_SAVE_SCENE,

		// Edit menu.
		EDITOR_COMMAND_PALETTE,
		PROJECT_FIND_IN_FILES,
		SCENE_QUICK_OPEN,
		SCENE_QUICK_OPEN_SCENE,
		SCENE_QUICK_OPEN_SCRIPT,
		SCENE_REDO,
		PROJECT_REPLACE_IN_FILES,
		SCENE_UNDO,

		// Project menu and its tools.
		TOOLS_BUILD_PROFILE_MANAGER,
		TOOLS_CLEAR_PROJECT_CACHE,
		TOOLS_CUSTOM,
		PROJECT_DOWNLOAD_SOURCE, // Web editor only.
		PROJECT_EXPORT,
		PROJECT_OPEN_SETTINGS,
		PROJECT_OPEN_USER_DATA_FOLDER,
		TOOLS_ORPHAN_RESOURCES,
		PROJECT_PACK_AS_ZIP,
		PROJECT_QUIT_TO_PROJECT_MANAGER,
		PROJECT_RELOAD_CURRENT_PROJECT,
		PROJECT_SETUP_ANDROID_BUILD,
		TOOLS_PROJECT_UPGRADE,
		PROJECT_VERSION_CONTROL,
		VCS_METADATA,
		VCS_SETTINGS,

		// Settings menu.
		EDITOR_OPEN_CONFIG_FOLDER,
		EDITOR_CONFIGURE_FBX_IMPORTER,
		EDITOR_OPEN_DATA_FOLDER,
		EDITOR_MANAGE_EXPORT_TEMPLATES,
		EDITOR_MANAGE_FEATURE_PROFILES,
		EDITOR_OPEN_SETTINGS,
		EDITOR_TAKE_SCREENSHOT,
		EDITOR_TOGGLE_FULLSCREEN,

		// Layouts and help.
		LAYOUT_DEFAULT,
		LAYOUT_DELETE,
		LAYOUT_SAVE,
		HELP_ABOUT,
		HELP_COMMUNITY,
		HELP_COPY_SYSTEM_INFO,
		HELP_DOCS,
		HELP_REPORT_A_BUG,
		HELP_SEARCH,

		// Update spinner.
		SPINNER_UPDATE_CONTINUOUSLY,
		SPINNER_UPDATE_SPINNER_HIDE,
		SPINNER_UPDATE_WHEN_CHANGED,

		// Commands with no menu item.
		SETTINGS_PICK_MAIN_SCENE,
		RESOURCE_SAVE,
		RESOURCE_SAVE_AS,
		SAVE_AND_RUN,
		SAVE_AND_RUN_MAIN_SCENE,
		SCENE_TAB_CLOSE,
		SCENE_TAB_SAVE_AS_AND_RUN,
		SCENE_TAB_SAVE_AS_MAIN_SCENE,
		SCENE_TAB_SAVE_SCENE,
	};

private:
	friend class EditorNodeBuilder;
	friend class EditorSceneReloader;
	friend class EditorSceneTabs;

	// Construction, shutdown and the objects shared by the whole editor.
	enum {
		MAX_INIT_CALLBACKS = 128,
	};
	static EditorNode *singleton;
	static int plugin_init_callback_count;
	static EditorPluginInitializeCallback plugin_init_callbacks[MAX_INIT_CALLBACKS];
	static Vector<EditorNodeInitCallback> _init_callbacks;
	EditorData editor_data;
	EditorSelectionHistory editor_history;
	EditorFolding editor_folding;
	EditorSelection *editor_selection = nullptr;
	EditorResourcePreview *resource_preview = nullptr;
	EditorExport *editor_export = nullptr;
	EditorLog *log = nullptr;
	EditorCommandPalette *command_palette = nullptr;
	EditorQuickOpenDialog *quick_open_dialog = nullptr;
	EditorQuickOpenDialog *quick_open_color_palette = nullptr;
	HistoryDock *history_dock = nullptr;
	EditorSettingsDialog *editor_settings_dialog = nullptr;
	ProjectSettingsEditor *project_settings_editor = nullptr;
	ProjectExportDialog *project_export = nullptr;
	FBXImporterManager *fbx_importer_manager = nullptr;
	EditorNativeShaderSourceVisualizer *native_shader_source_visualizer = nullptr;
	AiEditorHost *ai_host = nullptr;
	Button *todo_button = nullptr;
	Button *assistant_button = nullptr;
#ifndef ANDROID_ENABLED
	AndroidSDKManager *android_sdk_manager = nullptr;
#endif

	// Theme and icons. editor_node_theme.cpp and editor_node_icons.cpp
	Ref<Theme> theme;
	EditorIconManager *icon_manager = nullptr;
	bool use_system_accent_color = false;
	bool follow_system_theme = false;
	Color last_system_accent_color = Color(0, 0, 0, 0);
	Color last_system_base_color = Color(0, 0, 0, 0);
	bool last_dark_mode_state = false;
	HashMap<Pair<String, String>, Ref<Texture2D>> class_icon_cache;
	HashMap<String, Ref<Texture2D>> icon_type_cache;
	Ref<ImageTexture> default_thumbnail;
	void _update_theme(bool in_skip_creation = false);
	void _update_chrome_theme();
	void _update_system_menu_icons(bool in_dark_mode);
	void _check_system_theme_changed();
	void _build_icon_type_cache();
	Ref<Texture2D> _get_class_or_script_icon(const String &in_class, const String &in_script_path, const String &in_fallback = "", bool in_fallback_script_to_theme = false, bool in_skip_fallback_virtual = false);
	Ref<Texture2D> _get_theme_class_icon(const String &in_class, const String &in_fallback, bool in_skip_fallback_virtual);
	static void _file_dialog_thumbnail_callback(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, Ref<ImageTexture> in_texture);
	static Ref<Texture2D> _file_dialog_get_thumbnail(const String &in_path);
	static Ref<Texture2D> _file_dialog_get_icon(const String &in_path);
	virtual void input(const Ref<InputEvent> &in_event) override;
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;
	[[nodiscard]] bool _run_global_shortcut(const Ref<InputEvent> &in_event);
	void _toggle_selected_visibility();
	bool _is_project_data_missing();

	// The window and the frame around the main screen. editor_node.cpp
	Control *gui_base = nullptr;
#ifdef ANDROID_ENABLED
	VBoxContainer *base_vbox = nullptr; // It only contains the header chrome (which holds the title_bar), main_box, and vk_spacer.
	BoxContainer *main_box = nullptr; // It only contains the touch_actions_panel and main_vbox.
	TouchActionsPanel *touch_actions_panel = nullptr;
	Control *vk_spacer = nullptr;
	int last_vk_height = -1;
	void _screen_orientation_changed(int in_new_orientation);
	void _touch_actions_panel_mode_changed();
#endif
	VBoxContainer *main_vbox = nullptr;
	EditorTitleBar *title_bar = nullptr;
	EditorRunBar *project_run_bar = nullptr;
	HBoxContainer *right_menu_hb = nullptr;
	Control *right_menu_spacer = nullptr;
	Control *left_menu_spacer = nullptr;
	OptionButton *renderer = nullptr;
	MenuButton *update_spinner = nullptr;
	EditorMainScreen *editor_main_screen = nullptr;
	EditorSwitcher *main_screen_switcher = nullptr;
	SubViewport *scene_root = nullptr; // Root of the scene being edited.
	EditorBottomPanel *bottom_panel = nullptr;
	VSplitContainer *top_split = nullptr;
	DockSplitContainer *center_split = nullptr;
	DockSplitContainer *main_hsplit = nullptr;
	DockSplitContainer *left_l_vsplit = nullptr;
	DockSplitContainer *left_r_vsplit = nullptr;
	DockSplitContainer *right_l_vsplit = nullptr;
	DockSplitContainer *right_r_vsplit = nullptr;
	EditorDockManager *editor_dock_manager = nullptr;
	int old_split_ofs = 0;
	Button *distraction_free = nullptr;
	bool script_distraction_free = false;
	bool scene_distraction_free = false;
	bool portrait_mode = false;
	bool dimmed = false;
	DisplaySystemEnums::WindowMode prev_mode = DisplaySystemEnums::WINDOW_MODE_MAXIMIZED;
	bool was_window_windowed_last = false;
	bool unfocused_low_processor_usage_mode_enabled = true;
	void _vp_resized();
	void _viewport_resized();
	void _titlebar_resized();
	void _update_window_minimum_size();
	void _bottom_panel_resized();
	void _toggle_distraction_free_mode();
	void _toggle_fullscreen();

	// The main menu bar. editor_node_main_menu.cpp
	enum MenuType {
		MENU_TYPE_NONE,
		MENU_TYPE_GLOBAL,
		MENU_TYPE_COMPACT,
		MENU_TYPE_FULL,
	};
	MenuType menu_type = MENU_TYPE_NONE;
	Vector<PopupMenu *> main_menu_items;
	Control *menu_btn_spacer = nullptr;
	MenuBar *main_menu_bar = nullptr;
	MenuButton *main_menu_button = nullptr;
	PopupMenu *apple_menu = nullptr;
	PopupMenu *file_menu = nullptr;
	PopupMenu *export_as_menu = nullptr;
	PopupMenu *edit_menu = nullptr;
	PopupMenu *project_menu = nullptr;
	PopupMenu *tool_menu = nullptr;
	PopupMenu *vcs_actions_menu = nullptr;
	PopupMenu *debug_menu = nullptr;
	PopupMenu *settings_menu = nullptr;
	PopupMenu *editor_layouts = nullptr;
	PopupMenu *help_menu = nullptr;
	MenuType _wanted_menu_type() const;
	void _update_main_menu_type();
	void _destroy_main_menu();
	void _create_main_menu_bar();
	void _create_compact_main_menu();
	void _add_to_main_menu(const String &in_name_arg, PopupMenu *in_menu);
	void _build_file_menu(bool in_dark_mode);
	void _build_edit_menu(bool in_dark_mode);
	void _build_project_menu(bool in_dark_mode);
	void _build_settings_menu(bool in_dark_mode);
	void _build_help_menu(bool in_dark_mode);
	void _update_file_menu_opened();
	void _export_as_menu_option(int in_idx_arg);
	void _tool_menu_option(int in_idx_arg);
	void _version_control_menu_option(int in_idx_arg);

	// Running menu commands. editor_node_menu.cpp
	int current_menu_option = SCENE_NEW_SCENE;
	ConfirmationDialog *confirmation = nullptr;
	Button *confirmation_button = nullptr;
	ConfirmationDialog *save_confirmation = nullptr;
	bool stop_project_confirmation = false;
	bool stop_download_confirmation = false;
	void _menu_option(int in_option);
	void _menu_option_confirm(int in_option, bool in_confirmed);
	void _menu_confirm_current();
	void _project_menu_option(int in_option, bool in_confirmed);
	void _editor_menu_option(int in_option);
	void _help_menu_option(int in_option);
	void _close_editor_option(int in_option, bool in_confirmed);
	bool _try_finish_pending_step();
	bool _ask_to_stop_running(bool in_restart);
	void _popup_stop_confirmation(const String &in_text, bool in_restart);
	void _ask_to_save_before_closing(int in_option, bool in_restart);
	void _ask_to_save_other_data(bool in_restart);
	String _describe_unsaved_scenes(int in_option, bool in_restart);
	void _popup_save_confirmation(const String &in_text, bool in_restart);
	void _popup_scene_open_dialog(const String &in_title);
	void _popup_quick_open(const StringName &in_base_type);
	void _popup_pack_as_zip();
	void _popup_save_scene_as_dialog(const Entity &in_scene);
	void _begin_save_scene_as(int in_option);
	bool _save_open_scene(int in_option);
	void _save_data_of_rootless_scene(int in_option);
	bool _is_script_file_in_view() const;
	bool _try_save_script_in_view(int in_option);
	void _open_previous_scene();
	void _close_scene_tabs(int in_first, int in_except, int in_menu_option);
	void _set_tab_scene_as_main();
	void _run_tab_scene();
	void _show_tab_scene_in_filesystem();
	void _undo_with_log();
	void _redo_with_log();
	String _describe_history_step(bool in_undo, int in_history_id, const String &in_action) const;
	void _reload_saved_scene(bool in_confirmed);
	static String _get_unsaved_scene_dialog_text(const String &in_scene_filename, uint64_t in_opened_timestamp);
	void _start_android_setup(bool in_confirmed);
	void _download_project_source();
	void _open_about();
	void _set_update_spinner_setting(const String &in_key, const Variant &in_value);
	EditorAbout *about = nullptr;

	// Closing scenes and leaving the editor. editor_node_scene_close.cpp
	EditorSceneTabs *scene_tabs = nullptr;
	List<String> tabs_to_close;
	int tab_closing_idx = 0;
	int tab_closing_menu_option = -1;
	List<int> scenes_to_save_as;
	bool exiting = false;
	void _scene_tab_closed(int in_tab);
	void _cancel_close_scene_tab();
	void _cancel_confirmation();
	void _finish_tab_close();
	void _discard_changes(const String &in_str = String());
	void _prepare_save_confirmation_popup();
	String _describe_unsaved_scene(int in_tab);
	int _next_unsaved_scene(bool in_valid_filename, int in_start = 0);
	void _proceed_closing_scene_tabs();
	void _proceed_save_asing_scene_tabs();
	void _remove_scene(int in_idx_arg, bool in_change_tab = true);
	void _remove_edited_scene(bool in_change_tab = true);
	bool _is_closing_editor() const;
	void _restart_editor(bool in_goto_project_manager = false);
	void _exit_editor(int in_exit_code);

	// The edited scenes and their tabs. editor_node_scenes.cpp
	bool changing_scene = false;
	bool restoring_scenes = false;
	bool convert_old = false;
	String defer_load_scene;
	LocalVector<ObjectID> hdr_viewports;
	void _set_current_scene_nocheck(int in_idx_arg, bool in_ignore_state = false);
	void _set_current_scene(int in_idx_arg);
	void _attach_loaded_scene(Entity *in_scene, const Ref<Prefab> &in_prefab, const String &in_path);
	Error _load_scene_resource(const String &in_path, bool in_ignore_broken_deps, Ref<Prefab> &out_prefab);
	Ref<ConfigFile> _load_scene_config(const String &in_scene_path);
	void _set_main_scene_state(const Dictionary &in_state_arg);
	Dictionary _get_main_scene_state();
	bool _find_scene_in_use(Entity *in_node_arg, const String &in_path) const;

	// Saving scenes and resources. editor_node_save.cpp
	String saving_scene;
	Ref<Resource> saving_resource;
	HashSet<Ref<Resource>> saving_resources_in_path;
	EditorProgress *save_scene_progress = nullptr;
	AcceptDialog *save_accept = nullptr;
	EditorPlugin *plugin_to_save = nullptr;
	void _save_scene(String in_file, int idx = -1);
	void _save_scene_with_preview(String in_file, int in_idx_arg = -1);
	void _finish_scene_save(Entity *in_scene, const String &in_file, int in_idx);
	void _close_save_scene_progress();
	void _save_all_scenes();
	void _save_scene_silently();
	int _save_external_resources(bool in_also_save_external_data = false);
	bool _validate_scene_recursive(const String &in_filename, Entity *in_node_arg);
	void _save_editor_states(const String &in_file, int in_idx_arg = -1);
	bool _find_and_save_resource(Ref<Resource> in_res, HashMap<Ref<Resource>, bool> &processed, int32_t flags);
	void _save_edited_subresources(Entity *scene, HashMap<Ref<Resource>, bool> &processed, int32_t flags);
	bool _find_and_save_edited_subresources(Object *obj, HashMap<Ref<Resource>, bool> &processed, int32_t flags);
	Ref<Image> _capture_scene_image(int in_count_2d, int in_count_3d);
	void _write_scene_thumbnail(const String &in_file, int in_idx_arg);
	void _mark_unsaved_scenes();

	// Changes made outside the editor. editor_node_file_changes.cpp
	ConfirmationDialog *disk_changed = nullptr;
	Tree *disk_changed_list = nullptr;
	HashSet<String> disk_changed_scenes;
	bool disk_changed_project = false;
	Timer *scan_changes_timer = nullptr;
	void _scan_external_changes();
	void _resave_externally_modified_scenes(String in_str);
	void _reload_modified_scenes();
	void _resources_changed(const Vector<String> &in_resources);
	void _resources_reimporting(const Vector<String> &in_resources);
	void _resources_reimported(const Vector<String> &in_resources);
	void _sources_changed(bool in_exist);
	void _execute_upgrades();
	void _update_update_spinner();

	// Reloading instances of reimported scenes. editor_node_scene_reload.cpp
	void _notify_nodes_scene_reimported(Entity *in_node_arg, Array in_reimported_nodes);
	void _remove_all_not_owned_children(Entity *in_node_arg, Entity *in_owner);

	// Loading resources and reporting what is wrong with them.
	// editor_node_resources.cpp and editor_node_resource_tracking.cpp
	HashMap<Ref<Resource>, List<Entity *>> resource_count; // Keeps track of linked Resources from a Scene.
	bool resource_counter_queued = false;
	HashMap<String, HashSet<String>> dependency_errors;
	DependencyErrorDialog *dependency_error = nullptr;
	OrphanResourcesDialog *orphan_resources = nullptr;
	Vector<Ref<EditorResourceConversionPlugin>> resource_conversion_plugins;
	void _dialog_display_load_error(String in_file, Error in_error_arg);
	void _dialog_display_save_error(String in_file, Error in_error_arg);
	static void _dependency_error_report(const String &in_path, const String &in_dep, const String &in_type_arg);
	static void _resource_loaded(Ref<Resource> in_resource, const String &in_path);
	static void _resource_saved(Ref<Resource> in_resource, const String &in_path);

	// Inspector editing and editor plugins. editor_node_editing.cpp and editor_node_addons.cpp
	Vector<EditorPlugin *> editor_plugins;
	HashMap<String, EditorPlugin *> addon_name_to_plugin;
	LocalVector<String> pending_addons;
	HashMap<ObjectID, HashSet<EditorPlugin *>> active_plugins;
	EditorPluginList *editor_plugins_over = nullptr;
	EditorPluginList *editor_plugins_force_over = nullptr;
	EditorPluginList *editor_plugins_force_input_forwarding = nullptr;
	bool _initializing_plugins = false;
	void _edit_current(bool in_skip_foreign = false, bool in_skip_inspector_update = false);
	void _add_to_history(const Object *in_object, const String &in_property, bool in_inspector_only);
	void _node_renamed();
	void _hook_extension_plugins();
	EditorPlugin *_create_addon_plugin(const String &in_addon, const String &in_addon_path, const String &in_script_name);
	void _enable_pending_addons();
	void _update_addon_config();
	void _remove_plugin_from_enabled(const String &in_name_arg);
	void _retire_plugin(EditorPlugin *in_plugin);
	void _retire_unused_plugins(const ObjectID &in_owner_id, const Vector<EditorPlugin *> &in_still_used);
	[[nodiscard]] bool _take_plugin_from_other_owners(EditorPlugin *in_plugin, const ObjectID &in_owner_id);
	void _plugin_over_self_own(EditorPlugin *in_plugin);
	void _plugin_over_edit(EditorPlugin *in_plugin, Object *in_object, bool in_set_current = true);
	void _feature_profile_changed();
	bool _is_class_editor_disabled_by_feature_profile(const StringName &in_class);

	// Window layouts. editor_node_layouts.cpp
	Ref<ConfigFile> default_layout;
	bool overridden_default_layout = false;
	EditorLayoutsDialog *layout_dialog = nullptr;
	Timer *editor_layout_save_delay_timer = nullptr;
	bool load_editor_layout_done = false;
	void _update_layouts_menu();
	void _layout_menu_option(int in_id_arg);
	void _apply_layout_save(const String &in_name);
	void _apply_layout_delete(const String &in_name);
	void _load_editor_layout();
	void _save_editor_layout();
	void _save_open_scenes_to_config(Ref<ConfigFile> in_layout);
	void _load_open_scenes_from_config(Ref<ConfigFile> in_layout);
	void _save_central_editor_layout_to_config(Ref<ConfigFile> in_config_file);
	void _load_central_editor_layout_from_config(Ref<ConfigFile> in_config_file);
	void _save_window_settings_to_config(Ref<ConfigFile> in_layout, const String &in_section);

	// Recently opened and closed scenes. editor_node_recent.cpp
	PopupMenu *recent_scenes = nullptr;
	LocalVector<String> prev_closed_scenes;
	void _add_to_recent_scenes(const String &in_scene_arg);
	void _update_recent_scenes();
	void _open_recent_scene(int in_idx_arg);
	void _update_prev_closed_scenes(const String &in_scene_path, bool in_add_scene);
	void _quick_opened(const String &in_file_path);

	// Progress, errors and process output. editor_node_progress.cpp
	ProgressDialog *progress_dialog = nullptr;
	BackgroundProgress *progress_hb = nullptr;
	RichTextLabel *load_errors = nullptr;
	AcceptDialog *load_error_dialog = nullptr;
	bool load_errors_queued_to_display = false;
	RichTextLabel *execute_outputs = nullptr;
	AcceptDialog *execute_output_dialog = nullptr;
	AcceptDialog *warning = nullptr;
	PrintHandlerList print_handler;
	static void _log_io_message(const StringName &in_icon, const String &in_text);
	void _progress_dialog_visibility_changed();
	void _load_error_dialog_visibility_changed();
	static void _print_handler_impl(const String &in_string_arg, bool in_error_arg, bool in_rich);
	static void _print_handler(void *in_this, const String &in_string_arg, bool in_error_arg, bool in_rich);
	static void _file_access_close_error_notify_impl(const String &in_str);
	static void _file_access_close_error_notify(const String &in_str);
	void _close_messages();
	void _show_messages();

	// The startup sequence and work done each frame. editor_node_notifications.cpp
	bool requested_first_scan = false;
	bool waiting_for_first_scan = true;
	int update_spinner_step = 0;
	uint64_t update_spinner_step_msec = 0;
	uint64_t update_spinner_step_frame = 0;
	bool unsaved_cache = false;
	bool pending_translation_notification = false;
	HashSet<Ref<Translation>> tracked_translations;
	void _on_enter_stage();
	void _on_start();
	void _on_frame();
	void _on_exit_stage();
	void _on_focus_in();
	void _on_focus_out();
	void _advance_update_spinner();
	void _begin_first_scan();
	void _save_project_after_open();
	void _record_default_bottom_docks();
	void _on_editor_settings_changed();
	void _on_translation_changed();
	void _refresh_file_extension_sets();
	void _remove_lock_file();

	// Project settings and the title. editor_node_project_settings.cpp
	bool settings_overrides_changed = false;
	ConfirmationDialog *open_project_settings = nullptr;
	void _update_title();
	void _update_unsaved_cache();
	void _update_undo_redo_allowed();
	void _update_vsync_mode();
	void _update_from_settings();
	void _reload_project_settings();
	void _native_extensions_reloaded();
	void _update_translations();
	void _translation_resources_changed();
	void _queue_translation_notification();
	void _propagate_translation_notification();
	void _queue_resource_counter_changed();
	void _emit_resource_counter_changed();

	// The rendering method. editor_node_renderer.cpp
	ConfirmationDialog *video_restart_dialog = nullptr;
	void _update_renderer_color();
	void _renderer_selected(int in_index);
	String _to_rendering_method_display_name(const String &in_rendering_method) const;
	void _set_renderer_name_save_and_restart(const String &in_rendering_method);

	// Android builds. editor_node_android.cpp
	ConfirmationDialog *gradle_build_manage_templates = nullptr;
	ConfirmationDialog *install_android_build_template = nullptr;
	Label *install_android_build_template_message = nullptr;
	ConfirmationDialog *remove_android_build_template = nullptr;
	OptionButton *choose_android_export_profile = nullptr;
	Ref<EditorExportPreset> android_export_preset;
	EditorFileDialog *file_android_build_source = nullptr;
	void _setup_android_build(bool in_confirmed);
	void _android_export_preset_selected(int in_index);
	void _android_build_source_selected(const String &in_file);
	void _android_install_build_template();
	void _android_explore_build_templates();
	void _android_remove_build_templates(bool in_prompt_for_removal);

	// Exports, from the command line and from dialogs. editor_node_cmdline_export.cpp
	struct ExportDefer {
		String preset;
		String path;
		bool debug = false;
		bool pack_only = false;
		bool android_build_template = false;
		bool patch = false;
		Vector<String> patches;
	} export_defer;
	bool cmdline_mode = false;
	Error _run_deferred_export(const String &in_preset_name, String &out_message);
	Error _export_full_project(const Ref<EditorExportPlatform> &in_platform, const Ref<EditorExportPreset> &in_preset, const String &in_path);
	Error _export_data_pack(const Ref<EditorExportPlatform> &in_platform, const Ref<EditorExportPreset> &in_preset, const String &in_path);
	void _fs_changed();

	// Choosing files, the main scene and project data. editor_node_dialogs.cpp
	// and editor_node_project_checks.cpp
	EditorFileDialog *file = nullptr;
	EditorFileDialog *file_templates = nullptr;
	EditorFileDialog *file_export_lib = nullptr;
	EditorFileDialog *file_pack_zip = nullptr;
	HashSet<FileDialog *> file_dialogs;
	ConfirmationDialog *pick_main_scene = nullptr;
	Button *select_current_scene_button = nullptr;
	ConfirmationDialog *project_data_missing = nullptr;
	ConfirmationDialog *open_imported = nullptr;
	Button *new_inherited_button = nullptr;
	String open_import_request;
	bool immediate_dialog_confirmed = false;
	void _dialog_action(String in_file);
	void _set_main_scene_from_dialog(const String &in_file);
	void _apply_scene_save_dialog(const String &in_file);
	void _apply_resource_save_dialog(const String &in_file);
	void _apply_mesh_library_export(const String &in_file);
	void _pick_main_scene_custom_action(const String &in_custom_action_name);
	void _immediate_dialog_confirmed();
	void _inherit_request(String in_file);
	void _inherit_imported(const String &in_action_arg);
	void _open_imported();
	void _instantiate_request(const Vector<String> &in_files_arg);
	void _add_dropped_files_recursive(const Vector<String> &in_files_arg, String to_path);
	static void _file_dialog_register(FileDialog *in_dialog);
	static void _file_dialog_unregister(FileDialog *in_dialog);
	void _open_command_palette();
	void _palette_quick_open_dialog();
	Callable palette_file_selected_callback;
	HashSet<String> textfile_extensions;
	HashSet<String> other_file_extensions;
	HashSet<String> force_textfile_extensions;

	// Tools: screenshots, profiles, templates and system information.
	// editor_node_tools.cpp and editor_node_system_info.cpp
	Timer *screenshot_timer = nullptr;
	ExportTemplateManager *export_template_manager = nullptr;
	EditorFeatureProfileManager *feature_profile_manager = nullptr;
	EditorBuildProfileManager *build_profile_manager = nullptr;
	AudioStreamPreviewGenerator *audio_preview_gen = nullptr;
	DynamicFontImportSettingsDialog *fontdata_import_settings = nullptr;
	SceneImportSettingsDialog *scene_import_settings = nullptr;
	AudioStreamImportSettingsDialog *audio_stream_import_settings = nullptr;
	ProjectUpgradeTool *project_upgrade_tool = nullptr;
	bool run_project_upgrade_tool = false;
	ConfirmationDialog *clear_cache_dialog = nullptr;
	LocalVector<String> files_to_delete_on_exit;
	void _clear_cache_confirmed();
	void _request_screenshot();
	void _screenshot(bool in_use_utc = false);
	void _save_screenshot(const String &in_path);
	void _save_screenshot_with_embedded_process(int64_t in_w, int64_t in_h_arg, const String &in_emb_path, const Rect2i &in_rect_arg, const String &in_path);
	Ref<Image> _capture_editor_image();
	String _get_system_info() const;
	void _project_run_started();
	void _project_run_stopped();

protected:
	friend class FileSystemDock;

	static void register_members();
	void _notification(int in_what);

public:
	// The singleton and the parts of it that other editor code reaches for.
	static EditorNode *get_singleton() { return singleton; }
	static EditorData &get_editor_data() { return singleton->editor_data; }
	static EditorFolding &get_editor_folding() { return singleton->editor_folding; }
	EditorSelection *get_editor_selection() { return editor_selection; }
	EditorSelectionHistory *get_editor_selection_history() { return &editor_history; }
	static EditorLog *get_log() { return singleton->log; }
	static EditorBottomPanel *get_bottom_panel() { return singleton->bottom_panel; }
	static EditorMainScreen *get_editor_main_screen() { return singleton->editor_main_screen; }
	static EditorTitleBar *get_title_bar() { return singleton->title_bar; }
	static VSplitContainer *get_top_split() { return singleton->top_split; }
	static DockSplitContainer *get_center_split() { return singleton->center_split; }
	static Button *get_distraction_free_button() { return singleton->distraction_free; }
	Control *get_gui_base() { return gui_base; }
	SubViewport *get_scene_root() { return scene_root; } // Root of the scene being edited.
	EditorQuickOpenDialog *get_quick_open_dialog() { return quick_open_dialog; }
	PopupMenu *get_export_as_menu();
	ProjectSettingsEditor *get_project_settings() { return project_settings_editor; }
	Ref<Theme> get_editor_theme() const { return theme; }
	EditorPluginList *get_editor_plugins_over() { return editor_plugins_over; }
	EditorPluginList *get_editor_plugins_force_over() { return editor_plugins_force_over; }
	EditorPluginList *get_editor_plugins_force_input_forwarding() { return editor_plugins_force_input_forwarding; }
	EditorNode();
	~EditorNode();

	// State of the editor. editor_node.cpp
	// This is a very naive estimation, but we need something now. Will be reworked later.
	bool is_editor_ready() const { return is_inside_stage() && !waiting_for_first_scan; }
	bool is_exiting() const { return exiting; }
	bool is_portrait() const { return portrait_mode; }
	static bool is_cmdline_mode();
	bool is_changing_scene() const;
	bool is_multi_window_enabled() const;
	String get_multiwindow_support_tooltip_text() const;
	static bool has_unsaved_changes() { return singleton->unsaved_cache; }
	bool has_scenes_in_session();
	bool has_previous_closed_scenes() const;
	static HashMap<String, Variant> get_initial_settings();
	void set_unfocused_low_processor_usage_mode_enabled(bool in_enabled);
	void dim_editor(bool in_dimming);
	bool is_editor_dimmed() const;
	void set_distraction_free_mode(bool in_enter);
	bool is_distraction_free_mode_enabled() const;
	void update_distraction_free_mode();
	void update_distraction_free_button_theme();
	void set_center_split_offset(int in_offset_arg);
	void save_editor_layout_delayed();
	static void cleanup();

	// Public for use as signal callback.
	void _on_plugin_ready(Object *in_script, const String &in_activate_name);
	void _dropped_files(const Vector<String> &in_files_arg);
	void _copy_warning(const String &in_str);

	// Opening, closing and saving scenes.
	int new_scene();
	void new_inherited_scene() { _menu_option_confirm(SCENE_NEW_INHERITED_SCENE, false); }
	Error open_scene(const String &in_scene_arg, bool in_ignore_broken_deps = false, bool in_set_inherited = false, bool in_force_open_imported = false);
	Error load_scene(const String &in_scene_arg, bool in_ignore_broken_deps = false, bool in_set_inherited = false, bool in_force_open_imported = false, bool in_update_tabs = true);
	Error load_resource(const String &in_resource, bool in_ignore_broken_deps = false);
	Error load_scene_or_resource(const String &in_file, bool in_ignore_broken_deps = false, bool in_change_scene_tab_if_already_open = true);
	bool close_scene();
	void reload_scene(const String &in_path);
	void save_all_scenes();
	void save_scene_if_open(const String &in_scene_path);
	void save_scene_list(const HashSet<String> &in_scene_paths);
	void save_scene_to_path(String in_file, bool in_with_preview = true) {
		if (in_with_preview) {
			_save_scene_with_preview(in_file);
		} else {
			_save_scene(in_file);
		}
	}
	void save_before_run();
	void try_autosave();
	bool is_scene_open(const String &in_path);
	bool is_scene_unsaved(int in_idx_arg);
	bool is_scene_in_use(const String &in_path);
	static String adjust_scene_name_casing(const String &in_root_name);
	static String adjust_script_name_casing(const String &in_file_name, ScriptLanguage::ScriptNameCasing in_auto_casing);
	static void disambiguate_filenames(const Vector<String> in_full_paths, Vector<String> &out_filenames);
	Entity *get_edited_scene() { return editor_data.get_edited_scene_root(); }
	void set_edited_scene(Entity *in_scene_arg);
	void set_edited_scene_root(Entity *in_scene_arg, bool in_auto_add);
	void set_convert_old_scene(bool in_old) { convert_old = in_old; }
	void request_instantiate_scene(const String &in_path);
	void request_instantiate_scenes(const Vector<String> &in_files_arg);
	bool ensure_main_scene(bool in_from_native);

	// Resources.
	void save_resource(const Ref<Resource> &in_resource);
	void save_resource_as(const Ref<Resource> &in_resource, const String &in_at_path = String());
	void save_resource_in_path(const Ref<Resource> &in_resource, const String &in_path);
	bool is_resource_read_only(Ref<Resource> in_resource, bool in_foreign_resources_are_writable = false);
	bool is_resource_internal_to_scene(Ref<Resource> in_resource);
	void gather_resources(const Variant &in_variant, List<Ref<Resource>> &out_list, HashSet<Object *> &out_scanned_objects, bool in_subresources = false, bool in_allow_external = false);
	static bool find_recursive_resources(const Variant &in_variant, HashSet<Resource *> &out_resources_found);
	void update_resource_count(Entity *in_node_arg, bool in_remove = false);
	int get_resource_count(Ref<Resource> in_res);
	List<Entity *> get_resource_node_list(Ref<Resource> in_res);
	void update_node_reference(const Variant &in_value, Entity *in_node_arg, bool in_remove = false);
	void clear_node_reference(Ref<Resource> in_res);
	void replace_resources_in_scenes(
			const Vector<Ref<Resource>> &in_source_resources,
			const Vector<Ref<Resource>> &in_target_resource);
	void replace_resources_in_object(
			Object *in_object,
			const Vector<Ref<Resource>> &in_source_resources,
			const Vector<Ref<Resource>> &in_target_resource);
	static void setup_built_in_resource(const Ref<Resource> &in_resource, const String &in_owner_path);
	void save_default_environment();
	void add_resource_conversion_plugin(const Ref<EditorResourceConversionPlugin> &in_plugin);
	void remove_resource_conversion_plugin(const Ref<EditorResourceConversionPlugin> &in_plugin);
	Vector<Ref<EditorResourceConversionPlugin>> find_resource_conversion_plugin_for_resource(const Ref<Resource> &in_for_resource);
	Vector<Ref<EditorResourceConversionPlugin>> find_resource_conversion_plugin_for_type_name(const String &in_type_arg);

	// What the inspector shows and edits.
	void edit_entity(Entity *in_node_arg);
	void edit_resource(const Ref<Resource> &in_resource);
	void edit_foreign_resource(Ref<Resource> in_resource);
	void edit_current() { _edit_current(); }
	void edit_item(Object *in_object, Object *in_editing_owner, bool in_set_current = true);
	void edit_previous_item();
	void push_item(Object *in_object, const String &in_property = "", bool in_inspector_only = false);
	void push_node_item(Entity *in_node_arg);
	void push_item_no_inspector(Object *in_object);
	void hide_unused_editors(const Object *in_editing_owner = nullptr);
	void undo();
	void redo();

	// Editor plugins and extension points.
	static void add_editor_plugin(EditorPlugin *in_editor_arg, bool in_config_changed = false);
	static void remove_editor_plugin(EditorPlugin *in_editor_arg, bool in_config_changed = false);
	static void add_extension_editor_plugin(const StringName &in_class_name);
	static void remove_extension_editor_plugin(const StringName &in_class_name);
	void init_plugins();
	static void add_init_callback(EditorNodeInitCallback in_callback) { _init_callbacks.push_back(in_callback); }
	static void add_plugin_init_callback(EditorPluginInitializeCallback in_callback);
	void set_addon_plugin_enabled(const String &in_addon, bool in_enabled, bool in_config_changed = false);
	bool is_addon_plugin_enabled(const String &in_addon) const;
	void unload_editor_addons();
	void run_editor_script(const Ref<Script> &in_script);

	// Menus and drag and drop.
	void trigger_menu_option(int in_option, bool in_confirmed);
	void add_tool_menu_item(const String &in_name_arg, const Callable &in_callback);
	void add_tool_submenu_item(const String &in_name_arg, PopupMenu *in_submenu);
	void remove_tool_menu_item(const String &in_name_arg);
	void show_about() { _menu_option_confirm(HELP_ABOUT, false); }
	Dictionary drag_resource(const Ref<Resource> &in_res, Control *in_from);
	Dictionary drag_files_and_dirs(const Vector<String> &in_paths, Control *in_from);
	void setup_color_picker(ColorPicker *in_picker);
	void register_hdr_viewport(Viewport *in_viewport);
	void update_preview_themes(int in_mode);
	Ref<Texture2D> get_editor_theme_native_menu_icon(const StringName &in_name_arg, bool in_global_menu, bool in_dark_mode) const;

	// Icons and custom types.
	Ref<Texture2D> get_class_icon(const String &in_class, const String &in_fallback = "");
	Ref<Texture2D> get_object_icon(const Object *in_object, const String &in_fallback = "");
	bool is_object_of_custom_type(const Object *in_object, const StringName &in_class);
	StringName get_object_custom_type_name(const Object *in_object) const;
	Ref<Script> get_object_custom_type_base(const Object *in_object) const;

	// Messages and progress.
	static void add_io_error(const String &in_error_arg);
	static void add_io_warning(const String &in_warning);
	void show_warning(const String &in_text, const String &in_title = TTRC("Warning!"));
	void show_save_accept(const String &in_text, const String &in_ok_text = TTRC("OK"));
	static bool immediate_confirmation_dialog(const String &in_text, const String &in_ok_text = TTRC("OK"), const String &in_cancel_text = TTRC("Cancel"), uint32_t in_wrap_width = 0);
	int execute_and_show_output(const String &in_title, const String &in_path, const List<String> &in_arguments, bool in_close_on_ok = true, bool in_close_on_errors = false, String *out_output = nullptr);
	static void progress_add_task(const String &in_task, const String &in_label, int in_steps, bool in_can_cancel = false);
	static bool progress_task_step(const String &in_task, const String &in_state_arg, int in_step_arg = -1, bool in_force_refresh = true);
	static void progress_end_task(const String &in_task);
	static void progress_add_task_bg(const String &in_task, const String &in_label, int in_steps);
	static void progress_task_step_bg(const String &in_task, int in_step_arg = -1);
	static void progress_end_task_bg(const String &in_task);

	// Running the project, exporting and leaving.
	bool call_build();
	void call_run_scene(const String &in_scene_arg, Vector<String> &out_args_arg);
	void notify_all_debug_sessions_exited();
	ProcessID has_child_process(ProcessID in_pid) const;
	void stop_child_process(ProcessID in_pid);
	Error export_preset(const String &in_preset, const String &in_path, bool in_debug, bool in_pack_only, bool in_android_build_template, bool in_patch_arg, const Vector<String> &in_patches);
	bool is_project_exporting() const;
	void open_export_template_manager();
	Error setup_android_build_template(const Ref<EditorExportPreset> &in_preset, bool in_confirmed);
	bool validate_custom_directory();
	void restart_editor(bool in_goto_project_manager = false);

	// Project settings that override the editor.
	void open_setting_override(const String &in_property);
	void notify_settings_overrides_changed();
	String get_preview_locale() const;
	bool is_pseudolocalization_enabled() const;
	void set_preview_locale(const String &in_locale, bool in_pseudolocalization);

	// Keeping instances of a reimported scene. editor_node_scene_reload.cpp
	struct AdditiveNodeEntry {
		Entity *node = nullptr;
		EntityPath parent;
		Entity *owner = nullptr;
		int index = 0;
		// Used if the original parent node is lost
		Transform2D transform_2d;
		Transform3D transform_3d;
	};

	struct ConnectionWithEntityPath {
		Connection connection;
		EntityPath node_path;
	};

	struct ModificationNodeEntry {
		HashMap<StringName, Variant> property_table;
		List<ConnectionWithEntityPath> connections_to;
		List<Connection> connections_from;
		List<Entity::GroupInfo> groups;
	};

	struct InstanceModificationsEntry {
		Entity *original_node;
		String instance_path;
		List<Entity *> instance_list;
		HashMap<EntityPath, ModificationNodeEntry> modifications;
		List<AdditiveNodeEntry> addition_list;
	};

	struct SceneModificationsEntry {
		List<InstanceModificationsEntry> instance_list;
		HashMap<EntityPath, ModificationNodeEntry> other_instances_modifications;
	};

	struct SceneEditorDataEntry {
		bool is_editable = false;
		bool is_display_folded = false;
	};

	HashMap<int, SceneModificationsEntry> scenes_modification_table;
	List<String> scenes_reimported;
	List<String> resources_reimported;

	void preload_reimporting_with_path_in_edited_scenes(const List<String> &in_scenes);
	void reload_instances_with_path_in_edited_scenes();
	void find_all_instances_inheriting_path_in_node(Entity *in_root, Entity *in_node_arg, const String &in_instance_path, HashSet<Entity *> &in_instance_list);
	void _collect_instance_changes(Entity *in_scene_root, HashSet<Entity *> &in_instances, const String &in_path, SceneModificationsEntry &io_changes);
	void get_preload_scene_modification_table(
			Entity *in_edited_scene,
			Entity *in_reimported_root,
			Entity *in_node_arg, InstanceModificationsEntry &in_instance_modifications);
	void get_preload_modifications_reference_to_nodes(
			Entity *in_root,
			Entity *in_node_arg,
			HashSet<Entity *> &in_excluded_nodes,
			List<Entity *> &in_instance_list_with_children,
			HashMap<EntityPath, ModificationNodeEntry> &in_modification_table);
	void get_scene_editor_data_for_node(Entity *in_root, Entity *in_node_arg, HashMap<EntityPath, SceneEditorDataEntry> &in_table_arg);
	void update_node_from_node_modification_entry(Entity *in_node_arg, ModificationNodeEntry &in_node_modification);
	void replace_history_reimported_nodes(Entity *in_original_root_node, Entity *in_new_root_node, Entity *in_node_arg);
	bool is_additional_node_in_scene(Entity *in_edited_scene, Entity *in_reimported_root, Entity *in_node_arg);
	void get_children_nodes(Entity *in_node_arg, List<Entity *> &in_nodes);
	HashMap<StringName, Variant> get_modified_properties_for_node(Entity *in_node_arg, bool in_node_references_only);
	HashMap<StringName, Variant> get_modified_properties_reference_to_nodes(Entity *in_node_arg, List<Entity *> &in_nodes_referenced_by);
};

// A task shown in the background progress bar for as long as this object lives.
struct EditorProgressBG {
	EditorProgressBG(const String &in_task, const String &in_label, int in_amount) :
			task(in_task) {
		EditorNode::progress_add_task_bg(task, in_label, in_amount);
	}
	~EditorProgressBG() { EditorNode::progress_end_task_bg(task); }

	void step(int in_step_arg = -1) { EditorNode::progress_task_step_bg(task, in_step_arg); }

	String task;
};

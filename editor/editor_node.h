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

class AiEditorHost;

#ifndef ANDROID_ENABLED
class AndroidSDKManager;
#endif
class AcceptDialog;
class BoxContainer;
class ColorPicker;
class ConfirmationDialog;
class Control;
class FileDialog;
class HBoxContainer;
class ImageTexture;
class MenuBar;
class MenuButton;
class OptionButton;
class Panel;
class PanelContainer;
class RichTextLabel;
class SubViewport;
class TextureProgressBar;
class Timer;
class Translation;
class Tree;
class VBoxContainer;
class VSplitContainer;
class Window;

class AudioStreamImportSettingsDialog;
class AudioStreamPreviewGenerator;
class BackgroundProgress;
class DependencyErrorDialog;
class DockSplitContainer;
class DynamicFontImportSettingsDialog;
class EditorAbout;
class EditorBuildProfileManager;
class EditorBottomPanel;
class EditorCommandPalette;
class EditorDockManager;
class EditorExport;
class EditorExportPreset;
class EditorFeatureProfileManager;
class EditorFileDialog;
class EditorIconManager;
class EditorFolding;
class EditorLayoutsDialog;
class EditorLog;
class EditorMainScreen;
class EditorNativeShaderSourceVisualizer;
class EditorPluginList;
class EditorResourcePreview;
class EditorResourceConversionPlugin;
class EditorRunBar;
class EditorSceneTabs;
class EditorSelectionHistory;
class EditorSettingsDialog;
class EditorSwitcher;
class EditorTitleBar;
class ExportTemplateManager;
class EditorQuickOpenDialog;
class FBXImporterManager;
class FileSystemDock;
class HistoryDock;
class OrphanResourcesDialog;
class ProgressDialog;
class ProjectExportDialog;
class ProjectSettingsEditor;
class SceneImportSettingsDialog;
class ProjectUpgradeTool;

#ifdef ANDROID_ENABLED
class TouchActionsPanel;
#endif

struct EditorProgress {
	String task;
	bool force_background = false;
	bool step(const String &in_state_arg, int in_step_arg = -1, bool in_force_refresh = true);

	EditorProgress(const String &in_task, const String &in_label, int in_amount, bool in_can_cancel = false, bool in_force_background = false);
	~EditorProgress();
};

class EditorNode : public Entity {
	ORBLIT_CLASS(EditorNode, Entity);

public:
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

	enum MenuOptions {
		// File menu. The Undo, Redo and Quick Open ids belong to the Edit menu.
		SCENE_NEW_SCENE,
		SCENE_NEW_INHERITED_SCENE,
		SCENE_OPEN_SCENE,
		SCENE_OPEN_PREV,
		SCENE_OPEN_RECENT,
		SCENE_SAVE_SCENE,
		SCENE_SAVE_AS_SCENE,
		SCENE_SAVE_ALL_SCENES,
		SCENE_MULTI_SAVE_AS_SCENE,
		SCENE_QUICK_OPEN,
		SCENE_QUICK_OPEN_SCENE,
		SCENE_QUICK_OPEN_SCRIPT,
		SCENE_EXPORT_AS,
		SCENE_UNDO,
		SCENE_REDO,
		SCENE_RELOAD_SAVED_SCENE,
		SCENE_CLOSE,
		SCENE_CLOSE_ALL,
		SCENE_QUIT,

		FILE_EXPORT_MESH_LIBRARY,

		// Project menu. The Find in Files ids belong to the Edit menu.
		PROJECT_OPEN_SETTINGS,
		PROJECT_FIND_IN_FILES,
		PROJECT_REPLACE_IN_FILES,
		PROJECT_VERSION_CONTROL,
		PROJECT_EXPORT,
		PROJECT_PACK_AS_ZIP,
		PROJECT_SETUP_ANDROID_BUILD,
		PROJECT_OPEN_USER_DATA_FOLDER,
		PROJECT_DOWNLOAD_SOURCE, // Web editor only
		PROJECT_RELOAD_CURRENT_PROJECT,
		PROJECT_QUIT_TO_PROJECT_MANAGER,

		TOOLS_ORPHAN_RESOURCES,
		TOOLS_BUILD_PROFILE_MANAGER,
		TOOLS_PROJECT_UPGRADE,
		TOOLS_CLEAR_PROJECT_CACHE,
		TOOLS_CUSTOM,

		VCS_METADATA,
		VCS_SETTINGS,

		// Settings menu. The Command Palette id belongs to the Edit menu.
		EDITOR_OPEN_SETTINGS,
		EDITOR_COMMAND_PALETTE,
		EDITOR_TAKE_SCREENSHOT,
		EDITOR_TOGGLE_FULLSCREEN,
		EDITOR_OPEN_DATA_FOLDER,
		EDITOR_OPEN_CONFIG_FOLDER,
		EDITOR_MANAGE_FEATURE_PROFILES,
		EDITOR_MANAGE_EXPORT_TEMPLATES,
		EDITOR_CONFIGURE_FBX_IMPORTER,

		LAYOUT_SAVE,
		LAYOUT_DELETE,
		LAYOUT_DEFAULT,

		// Help menu.
		HELP_SEARCH,
		HELP_DOCS,
		HELP_COMMUNITY,
		HELP_COPY_SYSTEM_INFO,
		HELP_REPORT_A_BUG,
		HELP_ABOUT,

		// Update spinner menu.
		SPINNER_UPDATE_CONTINUOUSLY,
		SPINNER_UPDATE_WHEN_CHANGED,
		SPINNER_UPDATE_SPINNER_HIDE,

		// Non-menu options.
		SCENE_TAB_CLOSE,
		SCENE_TAB_SAVE_SCENE,
		SCENE_TAB_SAVE_AS_AND_RUN,
		SCENE_TAB_SAVE_AS_MAIN_SCENE,
		SAVE_AND_RUN,
		SAVE_AND_RUN_MAIN_SCENE,
		RESOURCE_SAVE,
		RESOURCE_SAVE_AS,
		SETTINGS_PICK_MAIN_SCENE,
	};

	struct ExecuteThreadArgs {
		String path;
		List<String> args;
		String output;
		Thread execute_output_thread;
		Mutex execute_output_mutex;
		int exitcode = 0;
		SafeFlag done;
	};

private:
	friend class EditorNodeBuilder;
	friend class EditorSceneReloader;
	friend class EditorSceneTabs;

	enum {
		MAX_INIT_CALLBACKS = 128,
	};

	struct ExportDefer {
		String preset;
		String path;
		bool debug = false;
		bool pack_only = false;
		bool android_build_template = false;
		bool patch = false;
		Vector<String> patches;
	} export_defer;

	static EditorNode *singleton;

	EditorData editor_data;
	EditorFolding editor_folding;
	EditorSelectionHistory editor_history;

	EditorCommandPalette *command_palette = nullptr;
	EditorQuickOpenDialog *quick_open_dialog = nullptr;
	EditorExport *editor_export = nullptr;
	AiEditorHost *ai_host = nullptr;
	Button *assistant_button = nullptr;
	EditorLog *log = nullptr;
	EditorNativeShaderSourceVisualizer *native_shader_source_visualizer = nullptr;
	EditorPluginList *editor_plugins_force_input_forwarding = nullptr;
	EditorPluginList *editor_plugins_force_over = nullptr;
	EditorPluginList *editor_plugins_over = nullptr;
	EditorQuickOpenDialog *quick_open_color_palette = nullptr;
	EditorResourcePreview *resource_preview = nullptr;
	EditorSelection *editor_selection = nullptr;
	EditorSettingsDialog *editor_settings_dialog = nullptr;
	HistoryDock *history_dock = nullptr;

	ProjectExportDialog *project_export = nullptr;
	ProjectSettingsEditor *project_settings_editor = nullptr;

	FBXImporterManager *fbx_importer_manager = nullptr;

	Vector<EditorPlugin *> editor_plugins;
	bool _initializing_plugins = false;
	HashMap<String, EditorPlugin *> addon_name_to_plugin;
	LocalVector<String> pending_addons;
	HashMap<ObjectID, HashSet<EditorPlugin *>> active_plugins;

	Control *gui_base = nullptr;
	VBoxContainer *main_vbox = nullptr;
	OptionButton *renderer = nullptr;

#ifdef ANDROID_ENABLED
	VBoxContainer *base_vbox = nullptr; // It only contains the header chrome (which holds the title_bar), main_box, and vk_spacer.
	BoxContainer *main_box = nullptr; // It only contains the touch_actions_panel and main_vbox.
	TouchActionsPanel *touch_actions_panel = nullptr;
	void _touch_actions_panel_mode_changed();

	Control *vk_spacer = nullptr;
	int last_vk_height = -1;
	void _screen_orientation_changed(int in_new_orientation);
#endif

	bool portrait_mode = false;

	ConfirmationDialog *video_restart_dialog = nullptr;

	// Split containers.
	DockSplitContainer *left_l_vsplit = nullptr;
	DockSplitContainer *left_r_vsplit = nullptr;
	DockSplitContainer *main_hsplit = nullptr;
	DockSplitContainer *right_l_vsplit = nullptr;
	DockSplitContainer *right_r_vsplit = nullptr;
	DockSplitContainer *center_split = nullptr;

	// Main tabs.
	EditorSceneTabs *scene_tabs = nullptr;

	int tab_closing_idx = 0;
	List<String> tabs_to_close;
	List<int> scenes_to_save_as;
	int tab_closing_menu_option = -1;

	bool exiting = false;
	bool dimmed = false;

	DisplaySystemEnums::WindowMode prev_mode = DisplaySystemEnums::WINDOW_MODE_MAXIMIZED;
	int old_split_ofs = 0;
	VSplitContainer *top_split = nullptr;
	Control *vp_base = nullptr;

	Control *left_menu_spacer = nullptr;
	Control *right_menu_spacer = nullptr;
	EditorTitleBar *title_bar = nullptr;
	EditorRunBar *project_run_bar = nullptr;
	HBoxContainer *right_menu_hb = nullptr;

	Control *menu_btn_spacer = nullptr;
	MenuButton *main_menu_button = nullptr;
	MenuBar *main_menu_bar = nullptr;

	PopupMenu *apple_menu = nullptr;
	PopupMenu *file_menu = nullptr;
	PopupMenu *edit_menu = nullptr;
	PopupMenu *project_menu = nullptr;
	PopupMenu *debug_menu = nullptr;
	PopupMenu *settings_menu = nullptr;
	PopupMenu *help_menu = nullptr;
	PopupMenu *tool_menu = nullptr;
	PopupMenu *export_as_menu = nullptr;
	Button *export_button = nullptr;

	Timer *screenshot_timer = nullptr;

	RichTextLabel *load_errors = nullptr;
	AcceptDialog *load_error_dialog = nullptr;
	bool load_errors_queued_to_display = false;

	RichTextLabel *execute_outputs = nullptr;
	AcceptDialog *execute_output_dialog = nullptr;

	Ref<Theme> theme;
	EditorIconManager *icon_manager = nullptr;

	bool follow_system_theme = false;
	bool use_system_accent_color = false;
	bool last_dark_mode_state = false;
	Color last_system_base_color = Color(0, 0, 0, 0);
	Color last_system_accent_color = Color(0, 0, 0, 0);

	PopupMenu *recent_scenes = nullptr;
	String _recent_scene;
	LocalVector<String> prev_closed_scenes;
	String defer_load_scene;
	Entity *_last_instantiated_scene = nullptr;

	ConfirmationDialog *confirmation = nullptr;
	bool stop_project_confirmation = false;
	bool stop_download_confirmation = false;
	Button *confirmation_button = nullptr;
	ConfirmationDialog *save_confirmation = nullptr;
	ConfirmationDialog *import_confirmation = nullptr;
	ConfirmationDialog *pick_main_scene = nullptr;
	ConfirmationDialog *open_project_settings = nullptr;
	Button *select_current_scene_button = nullptr;
	AcceptDialog *save_accept = nullptr;
	EditorAbout *about = nullptr;
	AcceptDialog *warning = nullptr;
	EditorPlugin *plugin_to_save = nullptr;

	bool overridden_default_layout = false;
	Ref<ConfigFile> default_layout;
	PopupMenu *editor_layouts = nullptr;
	EditorLayoutsDialog *layout_dialog = nullptr;

	ConfirmationDialog *gradle_build_manage_templates = nullptr;
	ConfirmationDialog *install_android_build_template = nullptr;
	ConfirmationDialog *remove_android_build_template = nullptr;
	Label *install_android_build_template_message = nullptr;
	OptionButton *choose_android_export_profile = nullptr;
	Ref<EditorExportPreset> android_export_preset;

	PopupMenu *vcs_actions_menu = nullptr;
	EditorFileDialog *file = nullptr;
	ExportTemplateManager *export_template_manager = nullptr;
	EditorFeatureProfileManager *feature_profile_manager = nullptr;
	EditorBuildProfileManager *build_profile_manager = nullptr;
	EditorFileDialog *file_templates = nullptr;
	EditorFileDialog *file_export_lib = nullptr;
	EditorFileDialog *file_android_build_source = nullptr;
	EditorFileDialog *file_pack_zip = nullptr;
	MenuButton *update_spinner = nullptr;

	EditorMainScreen *editor_main_screen = nullptr;
	EditorSwitcher *main_screen_switcher = nullptr;

	AudioStreamPreviewGenerator *audio_preview_gen = nullptr;
	ProgressDialog *progress_dialog = nullptr;
	BackgroundProgress *progress_hb = nullptr;

	DependencyErrorDialog *dependency_error = nullptr;
	HashMap<String, HashSet<String>> dependency_errors;
	OrphanResourcesDialog *orphan_resources = nullptr;
	ConfirmationDialog *open_imported = nullptr;
	Button *new_inherited_button = nullptr;
	String open_import_request;

	EditorDockManager *editor_dock_manager = nullptr;
	Timer *editor_layout_save_delay_timer = nullptr;
	Timer *scan_changes_timer = nullptr;
	Button *distraction_free = nullptr;
	Callable palette_file_selected_callback;

	EditorBottomPanel *bottom_panel = nullptr;

	Tree *disk_changed_list = nullptr;
	HashSet<String> disk_changed_scenes;
	bool disk_changed_project = false;
	ConfirmationDialog *disk_changed = nullptr;
	ConfirmationDialog *project_data_missing = nullptr;

	bool scene_distraction_free = false;
	bool script_distraction_free = false;

	bool changing_scene = false;
	bool cmdline_mode = false;
	bool convert_old = false;
	bool immediate_dialog_confirmed = false;
	bool restoring_scenes = false;
	bool settings_overrides_changed = false;
	bool unsaved_cache = false;

	bool requested_first_scan = false;
	bool waiting_for_first_scan = true;
	bool load_editor_layout_done = false;
	bool resource_counter_queued = false;

	HashSet<Ref<Translation>> tracked_translations;
	bool pending_translation_notification = false;

	int current_menu_option = 0;

	SubViewport *scene_root = nullptr; // Root of the scene being edited.

	Ref<Resource> saving_resource;
	HashSet<Ref<Resource>> saving_resources_in_path;
	HashMap<Ref<Resource>, List<Entity *>> resource_count; // Keeps track of linked Resources from a Scene.

	uint64_t update_spinner_step_msec = 0;
	uint64_t update_spinner_step_frame = 0;
	int update_spinner_step = 0;

	String saving_scene;
	EditorProgress *save_scene_progress = nullptr;

	DynamicFontImportSettingsDialog *fontdata_import_settings = nullptr;
	SceneImportSettingsDialog *scene_import_settings = nullptr;
	AudioStreamImportSettingsDialog *audio_stream_import_settings = nullptr;

	HashSet<String> force_textfile_extensions;
	HashSet<String> textfile_extensions;
	HashSet<String> other_file_extensions;
	HashSet<FileDialog *> file_dialogs;
	LocalVector<ObjectID> hdr_viewports;

	Vector<Ref<EditorResourceConversionPlugin>> resource_conversion_plugins;
	PrintHandlerList print_handler;

	HashMap<String, Ref<Texture2D>> icon_type_cache;
	HashMap<Pair<String, String>, Ref<Texture2D>> class_icon_cache;

	ProjectUpgradeTool *project_upgrade_tool = nullptr;
	bool run_project_upgrade_tool = false;
	ConfirmationDialog *clear_cache_dialog = nullptr;

	LocalVector<String> files_to_delete_on_exit;

	bool was_window_windowed_last = false;

	bool unfocused_low_processor_usage_mode_enabled = true;

#ifndef ANDROID_ENABLED
	AndroidSDKManager *android_sdk_manager = nullptr;
#endif

	static EditorPluginInitializeCallback plugin_init_callbacks[MAX_INIT_CALLBACKS];
	static int plugin_init_callback_count;
	static Vector<EditorNodeInitCallback> _init_callbacks;

	String _get_system_info() const;

	static void _dependency_error_report(const String &in_path, const String &in_dep, const String &in_type_arg) {
		ASSERT_IN_DEV_BUILD(Thread::get_caller_id() == Thread::get_main_id());
		if (!singleton->dependency_errors.has(in_path)) {
			singleton->dependency_errors[in_path] = HashSet<String>();
		}
		singleton->dependency_errors[in_path].insert(in_dep + "::" + in_type_arg);
	}

	static Ref<Texture2D> _file_dialog_get_icon(const String &in_path);
	static Ref<Texture2D> _file_dialog_get_thumbnail(const String &in_path);
	static void _file_dialog_thumbnail_callback(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, Ref<ImageTexture> in_texture);
	Ref<ImageTexture> default_thumbnail;

	static void _file_dialog_register(FileDialog *in_dialog);
	static void _file_dialog_unregister(FileDialog *in_dialog);

	static void _file_access_close_error_notify(const String &in_str);
	static void _file_access_close_error_notify_impl(const String &in_str);

	static void _print_handler(void *in_this, const String &in_string_arg, bool in_error_arg, bool in_rich);
	static void _print_handler_impl(const String &in_string_arg, bool in_error_arg, bool in_rich);
	static void _resource_saved(Ref<Resource> in_resource, const String &in_path);
	static void _resource_loaded(Ref<Resource> in_resource, const String &in_path);

	void _update_system_menu_icons(bool in_dark_mode);
	void _update_theme(bool in_skip_creation = false);
	void _build_icon_type_cache();
	void _enable_pending_addons();

	void _dialog_action(String in_file);

	void _add_to_history(const Object *in_object, const String &in_property, bool in_inspector_only);
	void _edit_current(bool in_skip_foreign = false, bool in_skip_inspector_update = false);
	void _dialog_display_save_error(String in_file, Error in_error_arg);
	void _dialog_display_load_error(String in_file, Error in_error_arg);

	void _menu_option(int in_option);
	void _menu_confirm_current();
	void _menu_option_confirm(int in_option, bool in_confirmed);
	bool _is_script_file_in_view() const;
	bool _try_save_script_in_view(int in_option);
	void _project_menu_option(int in_option, bool in_confirmed);
	void _editor_menu_option(int in_option);
	void _help_menu_option(int in_option);
	void _popup_scene_open_dialog(const String &in_title);
	void _popup_quick_open(const StringName &in_base_type);
	void _open_previous_scene();
	void _close_scene_tabs(int in_first, int in_except, int in_menu_option);
	bool _save_open_scene(int in_option);
	void _begin_save_scene_as(int in_option);
	void _save_data_of_rootless_scene(int in_option);
	void _popup_save_scene_as_dialog(const Entity &in_scene);
	void _set_tab_scene_as_main();
	void _run_tab_scene();
	void _show_tab_scene_in_filesystem();
	String _describe_history_step(bool in_undo, int in_history_id, const String &in_action) const;
	void _undo_with_log();
	void _redo_with_log();
	void _reload_saved_scene(bool in_confirmed);
	static String _get_unsaved_scene_dialog_text(const String &in_scene_filename, uint64_t in_opened_timestamp);
	void _set_update_spinner_setting(const String &in_key, const Variant &in_value);
	void _popup_pack_as_zip();
	void _start_android_setup(bool in_confirmed);
	void _download_project_source();
	void _toggle_fullscreen();
	void _open_about();
	void _close_editor_option(int in_option, bool in_confirmed);
	bool _try_finish_pending_step();
	bool _ask_to_stop_running(bool in_restart);
	void _ask_to_save_before_closing(int in_option, bool in_restart);
	void _ask_to_save_other_data(bool in_restart);
	String _describe_unsaved_scenes(int in_option, bool in_restart);
	void _popup_stop_confirmation(const String &in_text, bool in_restart);
	void _popup_save_confirmation(const String &in_text, bool in_restart);

	void _android_build_source_selected(const String &in_file);
	void _android_export_preset_selected(int in_index);
	void _android_install_build_template();
	void _android_explore_build_templates();
	void _android_remove_build_templates(bool in_prompt_for_removal);
	void _setup_android_build(bool in_confirmed);

	void _request_screenshot();
	void _screenshot(bool in_use_utc = false);
	void _save_screenshot(const String &in_path);
	void _save_screenshot_with_embedded_process(int64_t in_w, int64_t in_h_arg, const String &in_emb_path, const Rect2i &in_rect_arg, const String &in_path);

	void _check_system_theme_changed();

	void _tool_menu_option(int in_idx_arg);
	void _export_as_menu_option(int in_idx_arg);
	void _update_file_menu_opened();
	void _palette_quick_open_dialog();
	void _clear_cache_confirmed();

	void _remove_plugin_from_enabled(const String &in_name_arg);
	void _plugin_over_edit(EditorPlugin *in_plugin, Object *in_object, bool in_set_current = true);
	void _plugin_over_self_own(EditorPlugin *in_plugin);

	void _fs_changed();
	void _resources_reimporting(const Vector<String> &in_resources);
	void _resources_reimported(const Vector<String> &in_resources);
	void _sources_changed(bool in_exist);
	void _remove_lock_file();

	void _node_renamed();
	void _save_editor_states(const String &in_file, int in_idx_arg = -1);
	void _load_editor_plugin_states_from_config(const Ref<ConfigFile> &in_config_file);
	void _update_title();
	void _update_unsaved_cache();
	void _toggle_selected_visibility();
	[[nodiscard]] bool _run_global_shortcut(const Ref<InputEvent> &in_event);
	void _update_chrome_theme();
	Ref<Image> _capture_editor_image();
	void _hook_extension_plugins();
	EditorPlugin *_create_addon_plugin(const String &in_addon, const String &in_addon_path, const String &in_script_name);
	void _retire_plugin(EditorPlugin *in_plugin);
	void _retire_unused_plugins(const ObjectID &in_owner_id, const Vector<EditorPlugin *> &in_still_used);
	[[nodiscard]] bool _take_plugin_from_other_owners(EditorPlugin *in_plugin, const ObjectID &in_owner_id);
	void _set_main_scene_from_dialog(const String &in_file);
	void _apply_scene_save_dialog(const String &in_file);
	void _apply_mesh_library_export(const String &in_file);
	void _apply_resource_save_dialog(const String &in_file);
	void _apply_layout_save(const String &in_name);
	void _apply_layout_delete(const String &in_name);
	Error _run_deferred_export(const String &in_preset_name, String &out_message);
	Error _export_data_pack(const Ref<EditorExportPlatform> &in_platform, const Ref<EditorExportPreset> &in_preset, const String &in_path);
	Error _export_full_project(const Ref<EditorExportPlatform> &in_platform, const Ref<EditorExportPreset> &in_preset, const String &in_path);
	void _on_translation_changed();
	void _advance_update_spinner();
	void _on_frame();
	void _on_enter_stage();
	void _on_exit_stage();
	void _record_default_bottom_docks();
	void _save_project_after_open();
	void _on_start();
	void _on_focus_in();
	void _on_focus_out();
	void _refresh_file_extension_sets();
	void _on_editor_settings_changed();
	void _version_control_menu_option(int in_idx_arg);
	void _close_messages();
	void _show_messages();
	void _vp_resized();
	void _titlebar_resized();
	void _update_window_minimum_size();
	void _viewport_resized();

	void _update_undo_redo_allowed();

	int _save_external_resources(bool in_also_save_external_data = false);
	void _save_scene_silently();

	void _set_current_scene(int in_idx_arg);
	void _set_current_scene_nocheck(int in_idx_arg, bool in_ignore_state = false);
	void _nav_to_selected_scene();
	bool _validate_scene_recursive(const String &in_filename, Entity *in_node_arg);
	void _save_scene(String in_file, int idx = -1);
	void _save_all_scenes();
	int _next_unsaved_scene(bool in_valid_filename, int in_start = 0);
	void _discard_changes(const String &in_str = String());
	void _finish_tab_close();
	String _describe_unsaved_scene(int in_tab);
	void _scene_tab_closed(int in_tab);
	void _cancel_close_scene_tab();
	void _cancel_confirmation();

	void _prepare_save_confirmation_popup();

	void _inherit_request(String in_file);
	void _instantiate_request(const Vector<String> &in_files_arg);

	void _quick_opened(const String &in_file_path);
	void _open_command_palette();

	void _project_run_started();
	void _project_run_stopped();

	void _update_prev_closed_scenes(const String &in_scene_path, bool in_add_scene);

	void _add_to_recent_scenes(const String &in_scene_arg);
	void _update_recent_scenes();
	void _open_recent_scene(int in_idx_arg);

	void _add_dropped_files_recursive(const Vector<String> &in_files_arg, String to_path);

	void _update_vsync_mode();
	void _update_from_settings();
	void _native_extensions_reloaded();
	void _update_translations();
	void _translation_resources_changed();
	void _queue_translation_notification();
	void _propagate_translation_notification();
	void _queue_resource_counter_changed();
	void _emit_resource_counter_changed();

	void _renderer_selected(int in_index);
	void _update_renderer_color();
	String _to_rendering_method_display_name(const String &in_rendering_method) const;
	void _set_renderer_name_save_and_restart(const String &in_rendering_method);

	void _exit_editor(int in_exit_code);

	virtual void input(const Ref<InputEvent> &in_event) override;
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

	void _remove_edited_scene(bool in_change_tab = true);
	void _remove_scene(int in_idx_arg, bool in_change_tab = true);
	bool _find_and_save_resource(Ref<Resource> in_res, HashMap<Ref<Resource>, bool> &processed, int32_t flags);
	bool _find_and_save_edited_subresources(Object *obj, HashMap<Ref<Resource>, bool> &processed, int32_t flags);
	void _save_edited_subresources(Entity *scene, HashMap<Ref<Resource>, bool> &processed, int32_t flags);
	void _mark_unsaved_scenes();

	void _write_scene_thumbnail(const String &in_file, int in_idx_arg);
	Ref<Image> _capture_scene_image(int in_count_2d, int in_count_3d);
	void _finish_scene_save(Entity *in_scene, const String &in_file, int in_idx);
	void _save_scene_with_preview(String in_file, int in_idx_arg = -1);
	void _close_save_scene_progress();

	bool _find_scene_in_use(Entity *in_node_arg, const String &in_path) const;

	void _proceed_closing_scene_tabs();
	void _proceed_save_asing_scene_tabs();
	bool _is_closing_editor() const;
	void _restart_editor(bool in_goto_project_manager = false);

	Dictionary _get_main_scene_state();
	void _set_main_scene_state(const Dictionary &in_state_arg);
	Ref<ConfigFile> _load_scene_config(const String &in_scene_path);
	Error _load_scene_resource(const String &in_path, bool in_ignore_broken_deps, Ref<Prefab> &out_prefab);
	void _attach_loaded_scene(Entity *in_scene, const Ref<Prefab> &in_prefab, const String &in_path);

	void _save_editor_layout();
	void _load_editor_layout();

	void _save_central_editor_layout_to_config(Ref<ConfigFile> in_config_file);
	void _load_central_editor_layout_from_config(Ref<ConfigFile> in_config_file);

	void _save_window_settings_to_config(Ref<ConfigFile> in_layout, const String &in_section);

	void _save_open_scenes_to_config(Ref<ConfigFile> in_layout);
	void _load_open_scenes_from_config(Ref<ConfigFile> in_layout);

	void _update_layouts_menu();
	void _layout_menu_option(int in_id_arg);

	void _update_addon_config();

	void _toggle_distraction_free_mode();

	void _inherit_imported(const String &in_action_arg);
	void _open_imported();

	void _update_update_spinner();

	void _resources_changed(const Vector<String> &in_resources);
	void _scan_external_changes();
	void _reload_modified_scenes();
	void _reload_project_settings();
	void _resave_externally_modified_scenes(String in_str);

	void _feature_profile_changed();
	bool _is_class_editor_disabled_by_feature_profile(const StringName &in_class);

	Ref<Texture2D> _get_class_or_script_icon(const String &in_class, const String &in_script_path, const String &in_fallback = "", bool in_fallback_script_to_theme = false, bool in_skip_fallback_virtual = false);
	Ref<Texture2D> _get_theme_class_icon(const String &in_class, const String &in_fallback, bool in_skip_fallback_virtual);
	static void _log_io_message(const StringName &in_icon, const String &in_text);

	void _pick_main_scene_custom_action(const String &in_custom_action_name);

	void _immediate_dialog_confirmed();

	void _begin_first_scan();

	void _notify_nodes_scene_reimported(Entity *in_node_arg, Array in_reimported_nodes);

	void _remove_all_not_owned_children(Entity *in_node_arg, Entity *in_owner);

	void _progress_dialog_visibility_changed();
	void _load_error_dialog_visibility_changed();

	void _execute_upgrades();

	bool _is_project_data_missing();

	enum MenuType {
		MENU_TYPE_NONE,
		MENU_TYPE_GLOBAL,
		MENU_TYPE_COMPACT,
		MENU_TYPE_FULL,
	};
	MenuType menu_type = MENU_TYPE_NONE;
	MenuType _wanted_menu_type() const;
	void _destroy_main_menu();
	void _create_compact_main_menu();
	void _create_main_menu_bar();
	Vector<PopupMenu *> main_menu_items;

	void _build_file_menu(bool in_dark_mode);
	void _build_edit_menu(bool in_dark_mode);
	void _build_project_menu(bool in_dark_mode);
	void _build_settings_menu(bool in_dark_mode);
	void _build_help_menu(bool in_dark_mode);

	void _update_main_menu_type();
	void _add_to_main_menu(const String &in_name_arg, PopupMenu *in_menu);

	void _bottom_panel_resized();

protected:
	friend class FileSystemDock;

	static void register_members();
	void _notification(int in_what);

public:
	// Public for use as signal callback.
	void _on_plugin_ready(Object *in_script, const String &in_activate_name);
	void _dropped_files(const Vector<String> &in_files_arg);

	void init_plugins();

	bool call_build();
	void call_run_scene(const String &in_scene_arg, Vector<String> &out_args_arg);

	// This is a very naive estimation, but we need something now. Will be reworked later.
	bool is_editor_ready() const { return is_inside_stage() && !waiting_for_first_scan; }

	static EditorNode *get_singleton() { return singleton; }

	static EditorLog *get_log() { return singleton->log; }
	static EditorData &get_editor_data() { return singleton->editor_data; }
	static EditorFolding &get_editor_folding() { return singleton->editor_folding; }

	static EditorTitleBar *get_title_bar() { return singleton->title_bar; }
	static VSplitContainer *get_top_split() { return singleton->top_split; }
	static DockSplitContainer *get_center_split() { return singleton->center_split; }
	static EditorBottomPanel *get_bottom_panel() { return singleton->bottom_panel; }
	static EditorMainScreen *get_editor_main_screen() { return singleton->editor_main_screen; }

	static Button *get_distraction_free_button() { return singleton->distraction_free; }

	static String adjust_scene_name_casing(const String &in_root_name);
	static String adjust_script_name_casing(const String &in_file_name, ScriptLanguage::ScriptNameCasing in_auto_casing);

	static bool has_unsaved_changes() { return singleton->unsaved_cache; }
	static void disambiguate_filenames(const Vector<String> in_full_paths, Vector<String> &out_filenames);
	static void add_io_error(const String &in_error_arg);
	static void add_io_warning(const String &in_warning);
	static bool find_recursive_resources(const Variant &in_variant, HashSet<Resource *> &out_resources_found);

	static void progress_add_task(const String &in_task, const String &in_label, int in_steps, bool in_can_cancel = false);
	static bool progress_task_step(const String &in_task, const String &in_state_arg, int in_step_arg = -1, bool in_force_refresh = true);
	static void progress_end_task(const String &in_task);

	static void progress_add_task_bg(const String &in_task, const String &in_label, int in_steps);
	static void progress_task_step_bg(const String &in_task, int in_step_arg = -1);
	static void progress_end_task_bg(const String &in_task);

	static void add_editor_plugin(EditorPlugin *in_editor_arg, bool in_config_changed = false);
	static void remove_editor_plugin(EditorPlugin *in_editor_arg, bool in_config_changed = false);

	static void add_extension_editor_plugin(const StringName &in_class_name);
	static void remove_extension_editor_plugin(const StringName &in_class_name);

	static void add_plugin_init_callback(EditorPluginInitializeCallback in_callback);
	static void add_init_callback(EditorNodeInitCallback in_callback) { _init_callbacks.push_back(in_callback); }

	static bool immediate_confirmation_dialog(const String &in_text, const String &in_ok_text = TTRC("OK"), const String &in_cancel_text = TTRC("Cancel"), uint32_t in_wrap_width = 0);

	static bool is_cmdline_mode();

	static HashMap<String, Variant> get_initial_settings();

	static void cleanup();

	Ref<Texture2D> get_editor_theme_native_menu_icon(const StringName &in_name_arg, bool in_global_menu, bool in_dark_mode) const;

	EditorPluginList *get_editor_plugins_force_input_forwarding() { return editor_plugins_force_input_forwarding; }
	EditorPluginList *get_editor_plugins_force_over() { return editor_plugins_force_over; }
	EditorPluginList *get_editor_plugins_over() { return editor_plugins_over; }
	EditorSelection *get_editor_selection() { return editor_selection; }
	EditorSelectionHistory *get_editor_selection_history() { return &editor_history; }

	ProjectSettingsEditor *get_project_settings() { return project_settings_editor; }

	void trigger_menu_option(int in_option, bool in_confirmed);
	bool has_previous_closed_scenes() const;

	void new_inherited_scene() { _menu_option_confirm(SCENE_NEW_INHERITED_SCENE, false); }

	void update_distraction_free_mode();
	void set_distraction_free_mode(bool in_enter);
	bool is_distraction_free_mode_enabled() const;
	void update_distraction_free_button_theme();

	void set_center_split_offset(int in_offset_arg);

	void set_addon_plugin_enabled(const String &in_addon, bool in_enabled, bool in_config_changed = false);
	bool is_addon_plugin_enabled(const String &in_addon) const;

	void edit_entity(Entity *in_node_arg);
	void edit_resource(const Ref<Resource> &in_resource);

	void save_resource_in_path(const Ref<Resource> &in_resource, const String &in_path);
	void save_resource(const Ref<Resource> &in_resource);
	void save_resource_as(const Ref<Resource> &in_resource, const String &in_at_path = String());
	bool is_resource_internal_to_scene(Ref<Resource> in_resource);
	void gather_resources(const Variant &in_variant, List<Ref<Resource>> &out_list, HashSet<Object *> &out_scanned_objects, bool in_subresources = false, bool in_allow_external = false);
	void update_resource_count(Entity *in_node_arg, bool in_remove = false);
	void update_node_reference(const Variant &in_value, Entity *in_node_arg, bool in_remove = false);
	void clear_node_reference(Ref<Resource> in_res);
	int get_resource_count(Ref<Resource> in_res);
	List<Entity *> get_resource_node_list(Ref<Resource> in_res);

	void show_about() { _menu_option_confirm(HELP_ABOUT, false); }

	void push_item(Object *in_object, const String &in_property = "", bool in_inspector_only = false);
	void push_item_no_inspector(Object *in_object);
	void edit_previous_item();
	void edit_item(Object *in_object, Object *in_editing_owner, bool in_set_current = true);
	void push_node_item(Entity *in_node_arg);
	void hide_unused_editors(const Object *in_editing_owner = nullptr);

	void replace_resources_in_object(
			Object *in_object,
			const Vector<Ref<Resource>> &in_source_resources,
			const Vector<Ref<Resource>> &in_target_resource);
	void replace_resources_in_scenes(
			const Vector<Ref<Resource>> &in_source_resources,
			const Vector<Ref<Resource>> &in_target_resource);
	void edit_foreign_resource(Ref<Resource> in_resource);

	bool is_resource_read_only(Ref<Resource> in_resource, bool in_foreign_resources_are_writable = false);

	String get_multiwindow_support_tooltip_text() const;

	bool is_changing_scene() const;

	SubViewport *get_scene_root() { return scene_root; } // Root of the scene being edited.

	void set_edited_scene(Entity *in_scene_arg);
	void set_edited_scene_root(Entity *in_scene_arg, bool in_auto_add);
	Entity *get_edited_scene() { return editor_data.get_edited_scene_root(); }

	String get_preview_locale() const;
	bool is_pseudolocalization_enabled() const;
	void set_preview_locale(const String &in_locale, bool in_pseudolocalization);

	int new_scene();
	Error load_scene(const String &in_scene_arg, bool in_ignore_broken_deps = false, bool in_set_inherited = false, bool in_force_open_imported = false, bool in_update_tabs = true);
	Error open_scene(const String &in_scene_arg, bool in_ignore_broken_deps = false, bool in_set_inherited = false, bool in_force_open_imported = false);
	Error load_resource(const String &in_resource, bool in_ignore_broken_deps = false);
	Error load_scene_or_resource(const String &in_file, bool in_ignore_broken_deps = false, bool in_change_scene_tab_if_already_open = true);

	HashMap<StringName, Variant> get_modified_properties_for_node(Entity *in_node_arg, bool in_node_references_only);
	HashMap<StringName, Variant> get_modified_properties_reference_to_nodes(Entity *in_node_arg, List<Entity *> &in_nodes_referenced_by);

	void set_unfocused_low_processor_usage_mode_enabled(bool in_enabled);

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

	void update_node_from_node_modification_entry(Entity *in_node_arg, ModificationNodeEntry &in_node_modification);

	void get_scene_editor_data_for_node(Entity *in_root, Entity *in_node_arg, HashMap<EntityPath, SceneEditorDataEntry> &in_table_arg);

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
	void get_children_nodes(Entity *in_node_arg, List<Entity *> &in_nodes);
	bool is_additional_node_in_scene(Entity *in_edited_scene, Entity *in_reimported_root, Entity *in_node_arg);

	void replace_history_reimported_nodes(Entity *in_original_root_node, Entity *in_new_root_node, Entity *in_node_arg);

	bool is_scene_open(const String &in_path);
	bool is_multi_window_enabled() const;

	static void setup_built_in_resource(const Ref<Resource> &in_resource, const String &in_owner_path);
	void setup_color_picker(ColorPicker *in_picker);
	void register_hdr_viewport(Viewport *in_viewport);

	void request_instantiate_scene(const String &in_path);
	void request_instantiate_scenes(const Vector<String> &in_files_arg);

	void set_convert_old_scene(bool in_old) { convert_old = in_old; }

	void notify_all_debug_sessions_exited();

	ProcessID has_child_process(ProcessID in_pid) const;
	void stop_child_process(ProcessID in_pid);

	Ref<Theme> get_editor_theme() const { return theme; }
	void update_preview_themes(int in_mode);

	Ref<Script> get_object_custom_type_base(const Object *in_object) const;
	StringName get_object_custom_type_name(const Object *in_object) const;
	Ref<Texture2D> get_object_icon(const Object *in_object, const String &in_fallback = "");
	Ref<Texture2D> get_class_icon(const String &in_class, const String &in_fallback = "");

	bool is_object_of_custom_type(const Object *in_object, const StringName &in_class);

	void show_save_accept(const String &in_text, const String &in_ok_text = TTRC("OK"));
	void show_warning(const String &in_text, const String &in_title = TTRC("Warning!"));

	void _copy_warning(const String &in_str);

	Error export_preset(const String &in_preset, const String &in_path, bool in_debug, bool in_pack_only, bool in_android_build_template, bool in_patch_arg, const Vector<String> &in_patches);
	bool is_project_exporting() const;

	Control *get_gui_base() { return gui_base; }

	void save_scene_to_path(String in_file, bool in_with_preview = true) {
		if (in_with_preview) {
			_save_scene_with_preview(in_file);
		} else {
			_save_scene(in_file);
		}
	}

	bool close_scene();

	bool is_scene_in_use(const String &in_path);

	void save_editor_layout_delayed();
	void save_default_environment();

	void open_export_template_manager();

	void reload_scene(const String &in_path);

	void find_all_instances_inheriting_path_in_node(Entity *in_root, Entity *in_node_arg, const String &in_instance_path, HashSet<Entity *> &in_instance_list);
	void _collect_instance_changes(Entity *in_scene_root, HashSet<Entity *> &in_instances, const String &in_path, SceneModificationsEntry &io_changes);
	void preload_reimporting_with_path_in_edited_scenes(const List<String> &in_scenes);
	void reload_instances_with_path_in_edited_scenes();

	bool is_exiting() const { return exiting; }

	Dictionary drag_resource(const Ref<Resource> &in_res, Control *in_from);
	Dictionary drag_files_and_dirs(const Vector<String> &in_paths, Control *in_from);

	EditorQuickOpenDialog *get_quick_open_dialog() { return quick_open_dialog; }

	void add_tool_menu_item(const String &in_name_arg, const Callable &in_callback);
	void add_tool_submenu_item(const String &in_name_arg, PopupMenu *in_submenu);
	void remove_tool_menu_item(const String &in_name_arg);

	PopupMenu *get_export_as_menu();

	void save_all_scenes();
	void save_scene_if_open(const String &in_scene_path);
	void save_scene_list(const HashSet<String> &in_scene_paths);
	void save_before_run();
	void try_autosave();
	void restart_editor(bool in_goto_project_manager = false);
	void unload_editor_addons();

	void open_setting_override(const String &in_property);
	void notify_settings_overrides_changed();

	void dim_editor(bool in_dimming);
	bool is_editor_dimmed() const;

	void edit_current() { _edit_current(); }

	bool has_scenes_in_session();

	void undo();
	void redo();

	int execute_and_show_output(const String &in_title, const String &in_path, const List<String> &in_arguments, bool in_close_on_ok = true, bool in_close_on_errors = false, String *out_output = nullptr);

	Error setup_android_build_template(const Ref<EditorExportPreset> &in_preset, bool in_confirmed);

	EditorNode();
	~EditorNode();

	void add_resource_conversion_plugin(const Ref<EditorResourceConversionPlugin> &in_plugin);
	void remove_resource_conversion_plugin(const Ref<EditorResourceConversionPlugin> &in_plugin);
	Vector<Ref<EditorResourceConversionPlugin>> find_resource_conversion_plugin_for_resource(const Ref<Resource> &in_for_resource);
	Vector<Ref<EditorResourceConversionPlugin>> find_resource_conversion_plugin_for_type_name(const String &in_type_arg);

	bool ensure_main_scene(bool in_from_native);
	bool validate_custom_directory();
	void run_editor_script(const Ref<Script> &in_script);
	bool is_scene_unsaved(int in_idx_arg);

	bool is_portrait() const { return portrait_mode; }
};

struct EditorProgressBG {
	String task;
	void step(int in_step_arg = -1) { EditorNode::progress_task_step_bg(task, in_step_arg); }
	EditorProgressBG(const String &in_task, const String &in_label, int in_amount) {
		EditorNode::progress_add_task_bg(in_task, in_label, in_amount);
		task = in_task;
	}
	~EditorProgressBG() { EditorNode::progress_end_task_bg(task); }
};

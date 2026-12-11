/**************************************************************************/
/*  script_editor_plugin.h                                                */

#pragma once

#include "core/error/error_list.h"
#include "core/object/editor_language.h"
#include "core/object/script_language.h"
#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/script/script_editor_base.h"
#include "editor/widgets/editor_switcher.h"
#include "scene/resources/text_file.h"
#include "scene/ui/margin_container.h"

class CodeEditorBase;
class CodeTextEditor;
class EditorFileDialog;
class EditorHelp;
class EditorHelpSearch;
class FilterLineEdit;
class GraphScriptEditor;
class HSplitContainer;
class ItemList;
class TabContainer;
class Tree;
class WindowWrapper;

class ScriptEditorQuickOpen : public ConfirmationDialog {
	ORBLIT_CLASS(ScriptEditorQuickOpen, ConfirmationDialog);

	// Matches sit in a tree under the search box.
	Tree *search_options = nullptr;
	FilterLineEdit *search_box = nullptr;
	Vector<String> functions;
	String function;

	void _text_changed(const String &in_newtext);
	void _update_search();
	void _confirmed();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void popup_dialog(const Vector<String> &in_functions, bool in_dontclear = false);
	ScriptEditorQuickOpen();
};

class DocumentList : public VBoxContainer {
	ORBLIT_CLASS(DocumentList, VBoxContainer);

	struct ItemData {
		int index = 0;
		Ref<Texture2D> icon;
		String tooltip;
		String display_name;
		bool has_error = false;
		bool used_in_scene = false;
		bool tool = false;
		bool hidden = false;
	};

	DocumentEditorContainer *document_editor_container = nullptr;

	ItemList *item_list = nullptr;
	PopupMenu *context_menu = nullptr;
	LineEdit *filter = nullptr;
	LocalVector<ItemData> items;

	int temperature_history_size = 0;
	bool script_temperature_enabled = false;

	void _document_selected(int in_index);
	void _document_clicked(int in_index, Vector2 in_local_mouse_pos, MouseButton in_mouse_button_index);
	void _show_context_menu();

	void _update_item_list();
	void _apply_filter();
	void _apply_temperature_colors();
	ItemData _describe_tab(int in_tab, const Ref<Texture2D> &in_help_icon, const HashSet<Ref<Script>> &in_scene_scripts) const;

	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

protected:
	void _notification(int in_what);

public:
	void update_list();
	void ensure_current_is_visible();
	void goto_next_document(bool in_previous = false);
	void update_editor_settings();

	DocumentList(DocumentEditorContainer *in_document_editor_container);
};

class DocumentOutline : public VBoxContainer {
	ORBLIT_CLASS(DocumentOutline, VBoxContainer);

	DocumentEditorContainer *document_editor_container = nullptr;

	Tree *tree = nullptr;
	FilterLineEdit *filter = nullptr;
	HBoxContainer *buttons_hbox = nullptr;
	Button *sort_button = nullptr;

	// Which editor the outline follows, and which kinds of pages get an outline.
	Control *current_editor = nullptr;
	bool help_overview_enabled = false;
	bool members_overview_enabled = false;
	bool updating_outline = false;

	void _toggle_sort(bool in_alphabetic_sort);
	void _tree_selected();
	void _fill_members(CodeEditorBase *in_editor, const String &in_selected);
	void _fill_sections(EditorHelp *in_help, const String &in_selected);

protected:
	void _notification(int in_what);

public:
	void update_visibility();
	void update_outline();
	void update_editor_settings();

	DocumentOutline(DocumentEditorContainer *in_document_editor_container);
};

class EditorScriptCodeCompletionCache;
class FindInFiles;
class TextFile;
class TextEditorBase;
class CodeFileDialog;
class ShaderCreateDialog;

class DocumentEditorContainer : public MarginContainer, public LogicModes {
	ORBLIT_CLASS(DocumentEditorContainer, MarginContainer);

	// The ids below are stored in popup menus, so new ones go at the end of their group.
	enum MenuOptions {
		// File menu.
		FILE_MENU_NEW_INCLUDE,
		FILE_MENU_NEW_SHADER,
		FILE_MENU_NEW_TEXTFILE,
		FILE_MENU_NEW_SCRIPT,
		FILE_MENU_NEW,

		FILE_MENU_OPEN_RECENT,
		FILE_MENU_REOPEN_CLOSED,
		FILE_MENU_OPEN_INCLUDE,
		FILE_MENU_OPEN_SHADER,
		FILE_MENU_OPEN,

		FILE_MENU_SAVE_ALL,
		FILE_MENU_SAVE_AS,
		FILE_MENU_SAVE,

		FILE_MENU_INSPECT_NATIVE_SHADER_CODE,
		FILE_MENU_INSPECT,

		FILE_MENU_SHOW_IN_FILE_SYSTEM,
		FILE_MENU_COPY_UID,
		FILE_MENU_COPY_PATH,
		FILE_MENU_SOFT_RELOAD_TOOL,

		FILE_MENU_HISTORY_NEXT,
		FILE_MENU_HISTORY_PREV,

		FILE_MENU_THEME_SUBMENU,

		FILE_MENU_CLOSE_DOCS,
		FILE_MENU_CLOSE_TABS_BELOW,
		FILE_MENU_CLOSE_OTHER_TABS,
		FILE_MENU_CLOSE_ALL,
		FILE_MENU_CLOSE,

		FILE_MENU_RUN,

		FILE_MENU_SORT,
		FILE_MENU_MOVE_DOWN,
		FILE_MENU_MOVE_UP,

		// Search menu.
		HELP_SEARCH_FIND_PREVIOUS,
		HELP_SEARCH_FIND_NEXT,
		HELP_SEARCH_FIND,

		REPLACE_IN_FILES,
		SEARCH_IN_FILES,

		SEARCH_WEBSITE,
		SEARCH_HELP,

		// Theme submenu.
		THEME_SAVE_AS,
		THEME_RELOAD,
		THEME_IMPORT,
	};

	enum DocumentSortMode {
		SORT_BY_NAME,
		SORT_BY_PATH,
		SORT_BY_NONE,
	};

	enum DocumentNameDisplayMode {
		DISPLAY_NAME,
		DISPLAY_DIR_AND_NAME,
		DISPLAY_FULL_PATH,
	};

	enum {
		SCRIPT_EDITOR_FUNC_MAX = 32,
	};

	struct ScriptHistory {
		Dictionary state;
		Control *control = nullptr;
	};

	// The document list reads the sort and display settings directly.
	friend class DocumentList;

	// Header bar and menus.
	HBoxContainer *menu_hb = nullptr;
	MenuButton *debug_menu = nullptr;
	MenuButton *script_search_menu = nullptr;
	MenuButton *file_menu = nullptr;
	Button *toggle_files_button = nullptr;
	PopupMenu *theme_submenu = nullptr;
	PopupMenu *recent_scripts = nullptr;
	Button *site_search = nullptr;
	Button *help_search = nullptr;
	Button *script_back = nullptr;
	Button *script_forward = nullptr;
	// The name button sits between two spacers so it stays centered.
	HBoxContainer *script_name_button_hbox = nullptr;
	Button *script_name_button = nullptr;
	Control *script_name_button_right_spacer = nullptr;
	Control *script_name_button_left_spacer = nullptr;
	int script_name_width = 0;
	LocalVector<ScriptEditorBase::EditMenusBase *> editor_menus;

	// Body: side panels and the tab area.
	TabContainer *tab_container = nullptr;
	HSplitContainer *script_split = nullptr;
	VSplitContainer *list_split = nullptr;
	DocumentList *document_list = nullptr;
	DocumentOutline *document_outline = nullptr;
	FindReplaceBar *find_replace_bar = nullptr;

	// Dialogs.
	AcceptDialog *error_dialog = nullptr;
	ConfirmationDialog *erase_tab_confirm = nullptr;
	EditorFileDialog *file_dialog = nullptr;
	ScriptCreateDialog *script_create_dialog = nullptr;
	CodeFileDialog *code_file_dialog = nullptr;
	ShaderCreateDialog *shader_create_dialog = nullptr;
	Tree *disk_changed_list = nullptr;
	ConfirmationDialog *disk_changed = nullptr;
	int file_dialog_option;

	// Display settings.
	float zoom_factor = 1.0f;
	DocumentNameDisplayMode document_display_name_mode = DISPLAY_NAME;
	DocumentSortMode document_sort_by_mode = SORT_BY_NAME;
	bool document_sort_group_help_pages = false;
	bool highlight_scene_scripts = false;
	bool list_update_queued = false;

#ifdef ANDROID_ENABLED
	Control *virtual_keyboard_spacer = nullptr;
	int last_kb_height = -1;
#endif

	// Save and layout state.
	bool external_editor_active;
	bool convert_indent_on_save;
	bool trim_final_newlines_on_save;
	bool trim_trailing_whitespace_on_save;
	Timer *autosave_timer = nullptr;
	String config_section;
	Ref<ConfigFile> script_editor_cache;
	String cache_path;

	// File types.
	HashSet<String> handled_resource_types;
	HashSet<String> textfile_extensions;

	// Editor factories and highlighters are shared by every container.
	Vector<Ref<EditorSyntaxHighlighter>> syntax_highlighters;
	static CreateScriptEditorFunc script_editor_funcs[SCRIPT_EDITOR_FUNC_MAX];
	static int script_editor_func_count;

	// Tab history and the queue of tabs waiting to close.
	Vector<ScriptHistory> history;
	int history_pos;
	List<int> script_close_queue;
	List<String> previous_scripts;
	int edit_pass = 0;
	bool grab_focus_block = false;
	bool restoring_layout = false;

	// Window modes.
	bool is_main_editor = false;
	bool zen_mode = false;
	// The distraction-free state before Zen mode, so leaving Zen puts the docks back as they were.
	bool zen_was_distraction_free = false;
	bool whole_window = false;
	// The distraction-free state before a graph took the whole window, so leaving it puts the docks back.
	bool whole_window_was_distraction_free = false;
	Button *whole_window_button = nullptr;

	// The tab shown last in each mode, so a mode comes back to the script that was open in it.
	ObjectID last_mode_tab[MODE_NONE];
	Callable mode_listener;
	// Logic opens on Visual, because graph scripts are the only script language.
	Mode mode_selected = MODE_VISUAL;
	Control *mode_area = nullptr;
	Label *mode_area_title = nullptr;
	Button *mode_area_new = nullptr;

	// Scripts to reload once the running game is next idle.
	Vector<String> script_paths_to_reload;
	bool auto_reload_running_scripts = true;
	bool pending_auto_reload = false;

	// Construction, split by the part of the screen each step builds.
	void _build_layout();
	void _register_shortcuts();
	void _build_file_menu();
	void _build_search_and_debug_menus();
	void _build_name_button();
	void _build_search_and_history_buttons();
	void _build_header();
	void _build_disk_changed_dialog();
	void _build_dialogs();
	void _apply_theme_look();
	void _connect_editor_signals();

	// Menus.
	void _menu_option(int in_option);
	void _create_menu_option(int in_option);
	void _search_menu_option(int in_option, ScriptEditorBase *in_script_tab, EditorHelp *in_help_tab);
	void _tab_menu_option(int in_option, ScriptEditorBase *in_script_tab);
	void _script_menu_option(int in_option, ScriptEditorBase *in_tab);
	void _help_menu_option(int in_option, EditorHelp *in_help);
	void _theme_option(int in_option);
	void _show_save_theme_as_dialog();
	void _prepare_file_menu();
	void _file_menu_closed();
	void _update_online_doc();
	void _begin_file_dialog(int in_mode, int in_option);
	void _show_new_text_file_dialog();
	void _show_open_file_dialog();
	void _reopen_closed_script();
	void _save_current_as(ScriptEditorBase *in_tab);
	void _move_current_tab(int in_step);
	static void _warn_cannot_load(const String &in_path);

	// Tabs.
	bool _has_docs_tab() const;
	bool _has_script_tab() const;
	ScriptEditorBase *_script_tab_at(int in_index) const;
	ScriptEditorBase *_get_current_editor() const;
	void _close_tab(int in_idx_arg, bool in_save = true);
	void _close_current_tab(bool in_save = true);
	void _close_discard_current_tab(const String &in_str);
	void _close_docs_tab();
	void _queue_close_tabs();
	void _close_all_tabs();
	void _close_tabs_below();
	void _close_other_tabs();
	void _queue_tabs_for_close(int in_after, int in_skip);
	void _ask_close_current_unsaved_tab(ScriptEditorBase *in_seb);
	void _close_builtin_scripts_from_scene(const String &in_scene_arg);
	void _copy_script_path();
	void _copy_script_uid();
	void _show_error_dialog(const String &in_path);
	void _remember_closed_script(ScriptEditorBase *in_tab, bool in_save);
	void _forget_history_of(const Control *in_tab);

	// Recent scripts.
	Array _get_recent_files() const;
	void _set_recent_files(const Array &in_files);
	void _add_recent_script(const String &in_path);
	void _update_recent_scripts();
	bool _open_recent_path(const String &in_path);
	void _open_recent_script(int in_idx_arg);

	// Opening scripts and help pages in tabs.
	bool _open_in_external_editor(const Ref<Resource> &in_resource, int in_line, int in_col);
	int _find_open_tab(const Ref<Resource> &in_resource) const;
	void _show_open_tab(int in_tab, int in_line, int in_col, bool in_grab_focus);
	bool _open_new_editor_tab(const Ref<Resource> &in_resource, int in_line, int in_col, bool in_grab_focus);
	ScriptEditorBase *_make_editor_for(const Ref<Resource> &in_resource) const;
	void _attach_edit_menu(TextEditorBase *in_tab);
	void _install_syntax_highlighters(TextEditorBase *in_tab, const Ref<Resource> &in_resource);
	void _connect_text_tab(TextEditorBase *in_tab, const Ref<Resource> &in_resource, bool in_grab_focus);
	int _find_help_tab(const String &in_class) const;
	EditorHelp *_make_help_tab();
	void _add_help_tab(EditorHelp *in_page, const String &in_recent_name);
	void _help_search(const String &in_text = String());
	void _help_class_open(const String &in_class);
	void _help_class_goto(const String &in_desc_arg);

	// History.
	void _update_history_arrows();
	void _save_new_history(const Dictionary &in_state_arg, Control *in_control);
	void _save_previous_state(const Dictionary &in_state_arg, Control *in_control);
	bool _is_same_history_place(int in_earlier, int in_later) const;
	bool _find_history_repeat(int *out_first, int *out_length) const;
	void _compress_history_patterns(bool in_once);
	void _arrive_at_script_tab(ScriptEditorBase *in_tab, bool in_save_history);
	void _arrive_at_help_tab(EditorHelp *in_tab, bool in_save_history);
	void _go_to_tab(int in_idx_arg, bool in_save_history = false);
	void _update_history_pos(int in_new_pos);
	void _traverse_history_to(int in_pos);
	void _history_back();
	void _history_forward();
	void _roll_back_to_pre_tab();

	// Saving, loading and the files on disk.
	void _resave_scripts(const String &in_str);
	bool _test_script_times_on_disk(Ref<Resource> in_for_script = Ref<Resource>());
	void _update_modified_scripts_for_external_editor(Ref<Script> in_for_script = Ref<Script>());
	bool _script_exists(const String &in_path) const;
	void _add_callback(Object *in_obj, const String &in_function, const PackedStringArray &in_args);
	void _res_saved_callback(const Ref<Resource> &in_res);
	void _scene_saved_callback(const String &in_path);
	void _mark_built_in_scripts_as_saved(const String &in_parent_path);
	void _auto_format_text(ScriptEditorBase *in_seb);
	void _save_tab_resource(ScriptEditorBase *in_tab, HashSet<String> &out_scenes);
	void _file_dialog_action(const String &in_file);
	List<String> _get_recognized_extensions();
	Ref<TextFile> _load_text_file(const String &in_path, Error *out_error_arg) const;
	Error _save_text_file(Ref<TextFile> in_text_file, const String &in_path);
	void _files_moved(const String &in_old_file, const String &in_new_file);
	void _file_removed(const String &in_file);
	void _reload_scripts(bool in_refresh_only = false);
	bool _reload_changed_tab(ScriptEditorBase *in_tab, const Ref<Resource> &in_edited);
	void _autosave_scripts();
	void _update_autosave_timer();

	// Layout and settings.
	void _save_editor_state(ScriptEditorBase *in_editor_arg);
	void _save_layout();
	void _apply_editor_settings();
	void _update_filenames();
	String _tab_display_name(ScriptEditorBase *in_tab) const;
	static String _help_page_label(EditorHelp *in_help);
	bool _open_for_restore(const String &in_path);
	void _restore_script_tab(const Variant &in_entry, HashSet<String> &out_restored);
	void _sync_closed_script_cache(const HashSet<String> &in_restored);
	void _select_saved_tab(const Ref<ConfigFile> &in_layout);

	// Debugging.
	void _goto_script_line(Ref<RefCounted> in_script, int in_line);
	void _change_execution(Ref<RefCounted> in_script, int in_line = -1, bool in_set_arg = false);
	void _set_execution(Ref<RefCounted> in_script, int in_line) { _change_execution(in_script, in_line, true); }
	void _clear_execution(Ref<RefCounted> in_script) { _change_execution(in_script); }
	String _get_debug_tooltip(const String &in_text, Entity *in_se);
	void _resource_created(Ref<Resource> in_res);
	void _set_breakpoint(Ref<RefCounted> in_script, int in_line, bool in_enabled);
	void _clear_breakpoints();
	Array _get_cached_breakpoints_for_script(const String &in_path) const;
	void _live_auto_reload_running_scripts();

	// Modes.
	static Mode _get_tab_mode(const Control *in_tab);
	Control *_find_mode_tab(Mode in_mode) const;
	Control *_make_mode_area();
	void _select_mode(Mode in_mode);
	void _follow_current_tab();
	void _update_mode_area();
	void _code_files_created(const PackedStringArray &in_paths);
	void _register_text_file(const String &in_file);

	// Window state, the document list and the name button.
	void _toggle_files_pressed(bool in_pressed);
	GraphScriptEditor *_get_current_graph() const;
	void _update_list_split();
	void _toggle_zen_mode();
	void _update_whole_window();
	void _on_distraction_free_changed(bool in_enabled);
	void _toggle_whole_window();
	void _on_script_name_pressed();
	void _connect_to_scene();
	void _connect_to_scene_recursive(Entity *in_current);
	void _update_document_list();
	void _queue_update_list();
	void _calculate_script_name_button_size();
	void _calculate_script_name_button_ratio();
	void _update_document_name_button();

	// Input, zoom and validation.
	virtual void input(const Ref<InputEvent> &in_event) override;
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;
	bool _is_focus_inside() const;
	void _update_selected_editor_menu();
	void _update_find_replace_bar();
	void _split_dragged(float);
	void _validation_updated();
	void _set_script_zoom_factor(float in_zoom_factor);
	void _update_code_editor_zoom_factor(CodeTextEditor *in_code_text_editor);

protected:
	void _notification(int in_what);

public:
	static Dictionary get_context_data(Control *in_tab_control);

	// Opening and closing files.
	Ref<Resource> open_file(const String &in_file);
	bool can_open_file(const String &in_file) const;
	Error close_file(const String &in_file);
	void open_script_create_dialog(const String &in_base_name, const String &in_base_path);
	void open_text_file_create_dialog(const String &in_base_path, const String &in_base_name = "");

	// Saving and reloading.
	void apply_scripts() const;
	void reload_scripts(bool in_refresh_only = false);
	void reload_open_files();
	PackedStringArray get_unsaved_files() const;
	PackedStringArray get_unsaved_scripts() const;
	void save_current_script();
	void save_all_scripts();
	void save_current_script_as();
	void update_script_times();
	void sort_document_editors();

	void ensure_select_current();

	// The selected mode shows its area when the screen holds no tab of that mode. A help page keeps its place.
	static bool wants_mode_area(Mode in_selected, const Control *in_current);

	virtual Mode get_mode() const override { return mode_selected; }
	virtual void show_mode(Mode in_mode) override;
	virtual void set_mode_listener(const Callable &in_listener) override { mode_listener = in_listener; }

	void set_handled_resource_types(const HashSet<String> &in_file_types) { handled_resource_types = in_file_types; }

	_FORCE_INLINE_ bool edit(const Ref<Resource> &in_resource, bool in_grab_focus = true) { return edit(in_resource, -1, 0, in_grab_focus); }
	bool edit(const Ref<Resource> &in_resource, int in_line, int in_col, bool in_grab_focus = true);

	Control *get_active_editor() const;
	Vector<Control *> get_all_editors() const;
	void focus_active_editor();

	Vector<String> _get_breakpoints();
	void get_breakpoints(List<String> *in_breakpoints);

	void set_window_layout(Ref<ConfigFile> in_layout);
	void get_window_layout(Ref<ConfigFile> in_layout);

	Vector<Ref<Script>> get_open_scripts() const;
	ScriptEditorBase *get_resource_editor(const Ref<Resource> &in_res) const;

	ScriptEditorBase *get_current_editor() const { return _get_current_editor(); }

	bool script_goto_method(Ref<Script> in_script, const String &in_method);

	void edited_scene_changed();

	void goto_help(const String &in_desc_arg) { _help_class_goto(in_desc_arg); }
	void update_doc(const String &in_name_arg);
	void clear_docs_from_script(const Ref<Script> &in_script);
	void update_docs_from_script(const Ref<Script> &in_script);

	void trigger_live_script_reload(const String &in_script_path);

	void set_live_auto_reload_running_scripts(bool in_enabled);

	void register_syntax_highlighter(const Ref<EditorSyntaxHighlighter> &in_syntax_highlighter);
	void unregister_syntax_highlighter(const Ref<EditorSyntaxHighlighter> &in_syntax_highlighter);

	static void register_create_script_editor_function(CreateScriptEditorFunc in_func_arg);

	DocumentEditorContainer(bool in_is_main_editor, const String &in_config_section, const String &in_cache_path);
};

class ScriptEditor : public EditorDock {
	ORBLIT_CLASS(ScriptEditor, EditorDock);

	inline static ScriptEditor *script_editor = nullptr;

	DocumentEditorContainer *script_container = nullptr;

	EditorHelpSearch *help_search_dialog = nullptr;

	bool external_editor_active = false;

	void _on_find_in_files_result_selected(const String &in_path, int in_line_number, int in_begin, int in_end_arg);
	bool _show_resource_hit(const String &in_path, int in_line, int in_begin, int in_end);

	TypedArray<ScriptEditorBase> _get_open_script_editors() const;
	void _goto_line(int in_line);
	Ref<Script> _get_current_script();
	TypedArray<Script> _get_open_scripts() const;

	void _update_margins();
	void _apply_editor_settings();

protected:
	void _notification(int in_what);
	static void register_members();

	virtual void update_layout(EditorDock::DockLayout in_layout, int in_slot) override;

public:
	static ScriptEditor *get_singleton() { return script_editor; }

	DocumentEditorContainer *get_script_container() { return script_container; }

	bool should_use_external_editor(const Ref<Script> &in_for_script);
	void focus_editor();
	void focus_script_editor(const Ref<Resource> &in_for_resource);

	void reload_scripts(bool in_refresh_only = false) { script_container->reload_scripts(in_refresh_only); }

	void open_help_search_dialog(const String &in_search_text = String());

	void open_script_create_dialog(const String &in_base_name, const String &in_base_path) { script_container->open_script_create_dialog(in_base_name, in_base_path); }
	void open_text_file_create_dialog(const String &in_base_path, const String &in_base_name = "") { script_container->open_text_file_create_dialog(in_base_path, in_base_name); }
	Ref<Resource> open_file(const String &in_file) { return script_container->open_file(in_file); }
	Error close_file(const String &in_file) { return script_container->close_file(in_file); }

	_FORCE_INLINE_ bool edit(const Ref<Resource> &in_resource, bool in_grab_focus = true) { return edit(in_resource, -1, 0, in_grab_focus); }
	bool edit(const Ref<Resource> &in_resource, int in_line, int in_col, bool in_grab_focus = true) { return script_container->edit(in_resource, in_line, in_col, in_grab_focus); }

	Vector<String> _get_breakpoints() { return script_container->_get_breakpoints(); }
	void get_breakpoints(List<String> *in_breakpoints) { script_container->get_breakpoints(in_breakpoints); }

	void reload_open_files() { script_container->reload_open_files(); }
	PackedStringArray get_unsaved_files() const { return script_container->get_unsaved_files(); }
	void save_current_script() { script_container->save_current_script(); }
	void save_all_scripts() { script_container->save_all_scripts(); }
	void save_current_script_as() { script_container->save_current_script_as(); }
	void update_script_times() { script_container->update_script_times(); }

	void set_scene_root_script(const Ref<Script> &in_script);
	Vector<Ref<Script>> get_open_scripts() const { return script_container->get_open_scripts(); }

	ScriptEditorBase *get_current_editor() const { return script_container->get_current_editor(); }

	bool script_goto_method(Ref<Script> in_script, const String &in_method) { return script_container->script_goto_method(in_script, in_method); }

	void notify_script_close(const Ref<Script> &in_script);
	void notify_script_changed(const Ref<Script> &in_script);

	void goto_help(const String &in_desc_arg) { script_container->goto_help(in_desc_arg); }
	void update_doc(const String &in_name_arg) { script_container->update_doc(in_name_arg); }
	void clear_docs_from_script(const Ref<Script> &in_script) { script_container->clear_docs_from_script(in_script); }
	void update_docs_from_script(const Ref<Script> &in_script) { script_container->update_docs_from_script(in_script); }
	void rename_symbol(const String &in_symbol, const EditorLanguage::LookupResult &in_lookup);

	void trigger_live_script_reload(const String &in_script_path) { script_container->trigger_live_script_reload(in_script_path); }

	void set_live_auto_reload_running_scripts(bool in_enabled) { script_container->set_live_auto_reload_running_scripts(in_enabled); }

	void register_syntax_highlighter(const Ref<EditorSyntaxHighlighter> &in_syntax_highlighter) { script_container->register_syntax_highlighter(in_syntax_highlighter); }
	void unregister_syntax_highlighter(const Ref<EditorSyntaxHighlighter> &in_syntax_highlighter) { script_container->unregister_syntax_highlighter(in_syntax_highlighter); }

	static void register_create_script_editor_function(CreateScriptEditorFunc in_func_arg) { DocumentEditorContainer::register_create_script_editor_function(in_func_arg); }

	ScriptEditor();
	~ScriptEditor();
};

class ScriptEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(ScriptEditorPlugin, EditorPlugin);

	ScriptEditor *script_editor = nullptr;

	Ref<Shortcut> make_floating_shortcut;

	static inline ScriptEditorPlugin *script_editor_plugin = nullptr;

	bool skip_visible = false;

protected:
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

public:
	static ScriptEditorPlugin *get_singleton() { return script_editor_plugin; }

	static bool open_in_external_editor(const String &in_path, int in_line, int in_col, bool in_ignore_project = false);

	virtual String get_plugin_name() const override { return "Script"; }
	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;
	virtual void make_visible(bool in_visible) override;

	virtual String get_unsaved_status(const String &in_for_scene) const override;
	virtual void save_external_data() override;
	virtual void apply_changes() override { script_editor->get_script_container()->apply_scripts(); }

	virtual void set_window_layout(Ref<ConfigFile> in_layout) override;
	virtual void get_window_layout(Ref<ConfigFile> in_layout) override;

	virtual void get_breakpoints(List<String> *in_breakpoints) override { script_editor->get_breakpoints(in_breakpoints); }

	virtual void edited_scene_changed() override { script_editor->get_script_container()->edited_scene_changed(); }

	ScriptEditorPlugin();
	~ScriptEditorPlugin();
};

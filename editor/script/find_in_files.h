/**************************************************************************/
/*  find_in_files.h                                                       */

#pragma once

#include "core/containers/hash_map.h"
#include "core/object/editor_language.h"
#include "editor/docks/editor_dock.h"
#include "scene/ui/scroll_container.h"

// Performs the actual search.
class FindInFilesSearch : public Entity {
	ORBLIT_CLASS(FindInFilesSearch, Entity);

	// Config.
	String pattern;
	String include_string;
	String exclude_string;
	HashSet<String> extension_filter;
	String root_dir;
	bool whole_words = false;
	bool match_case = false;
	EditorLanguage::LookupResult symbol_rename;

	// State.
	HashSet<String> include_wildcards;
	HashSet<String> exclude_wildcards;
	bool searching = false;
	String current_dir;
	Vector<PackedStringArray> folders_stack;
	Vector<String> files_to_scan;
	int initial_files_count = 0;

	void _process();
	void _iterate();
	void _scan_dir(const String &in_path, PackedStringArray &out_out_folders, PackedStringArray &out_out_files_to_scan);
	void _scan_file(const String &in_fpath);

	bool _is_file_matched(const HashSet<String> &in_wildcards, const String &in_file_path, bool in_case_sensitive) const;

	void _calculate_wildcard(const String &in_text, HashSet<String> *out_hash_set);
	String _validate_filter_wildcard(const String &in_expression) const;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void copy_from(const FindInFilesSearch *in_other);

	void set_search_text(const String &in_pattern);
	void set_whole_words(bool in_whole_word);
	void set_match_case(bool in_match_case);
	void set_filter(const HashSet<String> &in_exts);
	void set_includes(const String &in_include_wildcards);
	void set_excludes(const String &in_exclude_wildcards);
	void set_folder(const String &in_folder);
	void set_symbol_rename(const EditorLanguage::LookupResult &in_symbol) { symbol_rename = in_symbol; }

	String get_search_text() const { return pattern; }
	bool get_whole_words() { return whole_words; }
	bool get_match_case() { return match_case; }
	HashSet<String> *get_filter() { return &extension_filter; }
	String get_includes() { return include_string; }
	String get_excludes() { return exclude_string; }
	String get_folder() { return root_dir; }
	EditorLanguage::LookupResult get_symbol_rename() const { return symbol_rename; }

	bool is_whole_words() const { return whole_words; }
	bool is_match_case() const { return match_case; }
	bool is_rename_mode() const { return !symbol_rename.script_path.is_empty(); }

	void start();
	void stop();

	bool is_searching() const { return searching; }
	float get_progress() const;
};

class LineEdit;
class CheckBox;
class FileDialog;
class HBoxContainer;
class SpinBox;
class Timer;
class Button;
class VBoxContainer;
class HFlowContainer;
class ConfirmationDialog;

// Prompts search parameters.
class FindInFilesSearchPanel : public ScrollContainer {
	ORBLIT_CLASS(FindInFilesSearchPanel, ScrollContainer);

	void _on_folder_button_pressed();
	void _on_folder_selected(String in_path);

	void _on_search_modified();
	void _on_search_submitted();
	void _emit_find_requested();
	void _toggle_replace_pressed(bool in_with_replace);
	void _on_replace_all_clicked(bool in_dialog);
	void _on_rename_apply(bool in_confirm);
	void _on_rename_discard();
	void _on_additional_options_toggled(bool in_toggled);
	void _on_add_new_tab_clicked();
	void _on_filter_toggled(bool in_pressed, const String &in_ext);
	void _update_finder();
	void _update_file_extensions(bool in_init);
	void _highlight_search_text();

	VBoxContainer *default_view = nullptr;

	FindInFilesSearch *finder = nullptr;
	Timer *debounce_timer = nullptr;
	CheckBox *toggle_replace_button = nullptr;
	LineEdit *search_text_line_edit = nullptr;

	HBoxContainer *folder_hbc = nullptr;
	Button *additional_options_button = nullptr;
	VBoxContainer *additional_options_vbc = nullptr;
	Button *match_case_checkbox = nullptr;
	Button *whole_words_checkbox = nullptr;
	Button *find_button = nullptr;

	HBoxContainer *replace_hbox = nullptr;
	LineEdit *replace_line_edit = nullptr;
	Button *replace_all_button = nullptr;
	ConfirmationDialog *replace_all_confirm = nullptr;
	CheckBox *dont_show_checkbox = nullptr;

	Label *filters_label = nullptr;
	FileDialog *folder_dialog = nullptr;
	HFlowContainer *filters_container = nullptr;
	HashMap<String, bool> filters_preferences;
	LineEdit *folder_line_edit = nullptr;
	LineEdit *includes_line_edit = nullptr;
	LineEdit *excludes_line_edit = nullptr;

	VBoxContainer *rename_view = nullptr;
	LineEdit *renamed_symbol_name = nullptr;
	LineEdit *rename_line_edit = nullptr;
	Button *apply_rename = nullptr;

	ConfirmationDialog *rename_confirm = nullptr;

protected:
	void _notification(int in_what);

	static void register_members();

public:
	void set_finder(FindInFilesSearch *in_finder, bool in_init);

	void set_search_text(const String &in_text);
	void set_replace_text(const String &in_text);
	void set_replace(bool in_replace_mode);

	String get_search_text() const;
	bool is_replace_pressed() const;
	bool is_rename_mode() const;
	HashSet<String> get_filter() const;

	LineEdit *get_replace_line_edit() const { return replace_line_edit; }
	LineEdit *get_rename_line_edit() const { return rename_line_edit; }

	FindInFilesSearchPanel();
};

class Button;
class Tree;
class TreeItem;
class ProgressBar;

// Display search results.
class FindInFilesResultsPanel : public MarginContainer {
	ORBLIT_CLASS(FindInFilesResultsPanel, MarginContainer);

	enum FindButtons {
		FIND_BUTTON_REPLACE,
		FIND_BUTTON_REMOVE,
	};

	struct Result {
		String base_text;
		int line_number = 0;
		int begin = 0;
		int end = 0;
		int begin_trimmed = 0;
	};

	struct ThemeCache {
		Color accent_color;
		Color removed_color;
		Color added_color;
		Color font_color;
	} theme_cache;

	FindInFilesSearch *finder = nullptr;
	Label *find_label = nullptr;
	Label *search_text_label = nullptr;
	Tree *results_display = nullptr;
	Label *status_label = nullptr;
	Button *new_tab_button = nullptr;
	Button *refresh_button = nullptr;
	Button *cancel_button = nullptr;
	Control *progress_bar_placeholder = nullptr;
	ProgressBar *progress_bar = nullptr;
	HashMap<String, TreeItem *> file_items;
	HashMap<TreeItem *, int> file_items_results_count;
	HashMap<TreeItem *, Result> result_items;
	bool with_replace = false;

	String replace_text;
	EditorLanguage::LookupResult symbol_rename;

	MarginContainer *results_mc = nullptr;

	void _on_button_clicked(TreeItem *in_item, int in_column, int in_id_arg, int in_mouse_button_index);
	void _remove_result(TreeItem *in_item);
	void _on_result_found(const String &in_fpath, int in_line_number, int in_begin, int in_end_arg, const String &in_text);
	void _on_theme_changed();
	void _on_finished();
	void _on_refresh_button_clicked();
	void _on_cancel_button_clicked();
	void _on_result_selected();
	void _on_item_edited();

	void _apply_replaces_in_file(const String &in_fpath, const Vector<Result> &in_locations, const String &in_new_text);
	void _update_matches_text();
	void _update_replace_preview();
	void _update_replace_item(TreeItem *in_item, const Result &in_result);

	void _draw_result_text(Object *in_item_obj, const Rect2 &in_rect_arg);
	void _draw_outlined_rect(RID in_canvas_item, const Rect2 &in_rect_arg, const Color &in_fill_color, const Color &in_outline_color);

	void _clear();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	FindInFilesSearch *get_finder() const { return finder; }
	Button *get_new_tab_button() { return new_tab_button; }
	String get_replace_text() { return replace_text; }

	void set_with_replace(bool in_with_replace);
	void set_replace_text(const String &in_text);
	void set_symbol_rename(const EditorLanguage::LookupResult &in_symbol);
	void set_search_labels_visibility(bool in_visible);

	void start_search();
	void stop_search();
	void replace_all();

	void update_layout(EditorDock::DockLayout in_layout, int in_slot);

	FindInFilesResultsPanel();
};

class PopupMenu;
class TabContainer;
class HSplitContainer;

// Contains several FindInFilesResultsPanels. A FindInFilesResultsPanel contains the results of a
// FindInFilesSearchPanel search, while a FindInFilesContainer can contain several FindInFilesResultsPanels
// so that multiple search results can remain at the same time.
class FindInFilesContainer : public EditorDock {
	ORBLIT_CLASS(FindInFilesContainer, EditorDock);

	enum PanelMenuOptions {
		PANEL_CLOSE,
		PANEL_CLOSE_OTHERS,
		PANEL_CLOSE_RIGHT,
		PANEL_CLOSE_ALL,
	};

	HSplitContainer *hsplit = nullptr;
	FindInFilesSearchPanel *search_control = nullptr;
	TabContainer *tabs = nullptr;
	Button *new_tab_button = nullptr;
	bool update_bar = true;
	PopupMenu *tabs_context_menu = nullptr;

	void _on_tab_close_pressed(int in_tab);
	void _on_tab_changed();
	void _update_bar_visibility();
	void _bar_menu_option(int in_option);
	void _bar_input(const Ref<InputEvent> &in_input);
	void _on_theme_changed();

	void _update_current_title();
	void _close_current_tab();

	void _result_selected(const String &in_fpath, int in_line_number, int in_begin, int in_end_arg);
	void _files_modified();
	void _close_panel(FindInFilesResultsPanel *in_panel);
	void _set_replace_text(String in_text);
	void _replace_all();
	void _on_dock_closed();
	void _start_find_in_files();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	virtual void update_layout(EditorDock::DockLayout in_layout, int in_slot) override;

	FindInFilesSearchPanel *get_search_control() { return search_control; }
	FindInFilesResultsPanel *create_new_panel();
	void create_rename_control(const String &in_symbol, const EditorLanguage::LookupResult &in_lookup);

	FindInFilesContainer();
};

class FindInFiles : public Object {
	ORBLIT_CLASS(FindInFiles, Object);

	FindInFilesContainer *container = nullptr;

	static inline FindInFiles *find_in_files = nullptr;

public:
	static FindInFiles *get_singleton() { return find_in_files; }

	FindInFilesContainer *get_container() { return container; }

	void open_dock(const String &in_initial_text = "", bool in_replace_arg = false);

	FindInFiles();
};

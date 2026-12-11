/**************************************************************************/
/*  find_in_files_search_panel.h                                          */

#pragma once

#include "core/containers/hash_map.h"
#include "editor/script/find_in_files_search.h"
#include "scene/ui/scroll_container.h"

class Button;
class CheckBox;
class ConfirmationDialog;
class FileDialog;
class HBoxContainer;
class HFlowContainer;
class Label;
class LineEdit;
class Timer;
class VBoxContainer;

// Where a search, a replacement or a symbol rename is typed in. It writes what
// is typed into the search of the result tab that is in front.
class FindInFilesSearchPanel : public ScrollContainer {
	ORBLIT_CLASS(FindInFilesSearchPanel, ScrollContainer);

	FindInFilesSearch *finder = nullptr;
	Timer *debounce_timer = nullptr;

	VBoxContainer *default_view = nullptr;
	LineEdit *search_text_line_edit = nullptr;
	Button *whole_words_checkbox = nullptr;
	Button *match_case_checkbox = nullptr;
	CheckBox *toggle_replace_button = nullptr;
	HBoxContainer *replace_hbox = nullptr;
	LineEdit *replace_line_edit = nullptr;
	Button *replace_all_button = nullptr;
	ConfirmationDialog *replace_all_confirm = nullptr;
	CheckBox *dont_show_checkbox = nullptr;

	Label *filters_label = nullptr;
	LineEdit *folder_line_edit = nullptr;
	FileDialog *folder_dialog = nullptr;
	LineEdit *excludes_line_edit = nullptr;
	LineEdit *includes_line_edit = nullptr;
	HFlowContainer *filters_container = nullptr;
	// Kept while an extension is off the list, so it returns as it was.
	HashMap<String, bool> filters_preferences;

	VBoxContainer *rename_view = nullptr;
	LineEdit *renamed_symbol_name = nullptr;
	LineEdit *rename_line_edit = nullptr;
	ConfirmationDialog *rename_confirm = nullptr;

	void _build_find_row();
	void _build_replace_row();
	void _build_replace_confirm();
	void _build_filters();
	void _build_folder_row(VBoxContainer *p_parent);
	LineEdit *_add_path_filter(VBoxContainer *p_parent, const String &p_name, const String &p_tooltip, const String &p_example);
	Button *_make_option_toggle(const String &p_tooltip);
	void _search_on_edit(LineEdit *p_edit);
	void _build_rename_view();
	void _update_file_extensions(bool p_init);
	void _ask_to_accept_rename_risk();

	void _on_folder_button_pressed();
	void _on_folder_selected(const String &p_path);
	void _on_search_modified();
	void _on_search_submitted();
	void _emit_find_requested();
	void _toggle_replace_pressed(bool p_with_replace);
	void _on_replace_all_clicked(bool p_ask_first);
	void _on_rename_apply(bool p_confirmed);
	void _on_rename_discard();
	void _on_filter_toggled(bool p_pressed, const String &p_extension);
	void _update_finder();
	void _highlight_search_text();

protected:
	void _notification(int p_what);
	static void register_members();

public:
	void set_finder(FindInFilesSearch *p_finder, bool p_init);
	// Shows another tab's search without running it.
	void show_search(FindInFilesSearch *p_finder, const String &p_replace_text);
	void show_rename(FindInFilesSearch *p_finder);
	// Called when no result tab is left, so no search can start later.
	void cancel_pending_search();

	void set_search_text(const String &p_text);
	void set_replace_text(const String &p_text);
	void set_replace(bool p_replace_mode);

	[[nodiscard]] String get_search_text() const;
	[[nodiscard]] bool is_replace_pressed() const;
	[[nodiscard]] bool is_rename_mode() const;
	[[nodiscard]] HashSet<String> get_filter() const;

	[[nodiscard]] LineEdit *get_replace_line_edit() const { return replace_line_edit; }
	[[nodiscard]] LineEdit *get_rename_line_edit() const { return rename_line_edit; }

	FindInFilesSearchPanel();
};

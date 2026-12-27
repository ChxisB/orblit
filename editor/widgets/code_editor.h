/**************************************************************************/
/*  code_editor.h                                                         */

#pragma once

#include "core/object/editor_language.h"
#include "editor/widgets/code_editor_rules.h"
#include "editor/widgets/code_symbols.h"
#include "scene/ui/box_container.h"
#include "scene/ui/code_edit.h"
#include "scene/ui/dialogs.h"

class Button;
class CheckBox;
class CodeSnippetTool;
class CodeTextEditor;
class InputEventKey;
class Label;
class LineEdit;
class MenuButton;
class RichTextLabel;
class Timer;

// The small popup of the line and column button. It previews the line while the user types.
class GotoLinePopup : public PopupPanel {
	ORBLIT_CLASS(GotoLinePopup, PopupPanel);

	LineEdit *line_input = nullptr;
	CodeTextEditor *text_editor = nullptr;
	Variant original_state; // Restored when the popup is cancelled.

	void _goto_line();
	void _submit();

protected:
	void _notification(int in_what);
	virtual void _input_from_window(const Ref<InputEvent> &in_event) override;

public:
	void popup_find_line(CodeTextEditor *in_text_editor);

	GotoLinePopup();
};

// One bar is shared by every script editor and follows the editor that is shown.
class FindReplaceBar : public HBoxContainer {
	ORBLIT_CLASS(FindReplaceBar, HBoxContainer);

	CodeTextEditor *base_text_editor = nullptr;
	CodeEdit *text_editor = nullptr;

	// The state of the search. A count of -1 means it is not counted yet.
	uint32_t flags = 0;
	int result_line = 0;
	int result_col = 0;
	int results_count_to_current = -1;
	int results_count = -1;
	bool preserve_cursor = false; // A search that only refreshes the count must not move the caret.
	bool replace_all_mode = false; // Replace all steps through the matches with the plain search calls.

	// The row of the search.
	Button *toggle_replace_button = nullptr;
	LineEdit *search_text = nullptr;
	Label *matches_label = nullptr;
	Button *find_prev = nullptr;
	Button *find_next = nullptr;
	Button *hide_button = nullptr;
	CheckBox *case_sensitive = nullptr;
	CheckBox *whole_words = nullptr;

	// The row of the replace, hidden until it is asked for.
	LineEdit *replace_text = nullptr;
	Button *replace = nullptr;
	Button *replace_all = nullptr;
	CheckBox *selection_only = nullptr;
	HBoxContainer *hbc_button_replace = nullptr;
	HBoxContainer *hbc_option_replace = nullptr;

	virtual void input(const Ref<InputEvent> &in_event) override;

	void _build_search_row(VBoxContainer *in_fields, VBoxContainer *in_buttons, VBoxContainer *in_options);
	void _build_replace_row(VBoxContainer *in_fields, VBoxContainer *in_buttons, VBoxContainer *in_options);

	[[nodiscard]] Point2i _get_search_start(CodeEditorRules::FindStep in_step) const;
	[[nodiscard]] bool _get_selection_bounds(CodeEditorRules::ReplaceBounds &out_bounds) const;
	[[nodiscard]] bool _is_stepping_blocked() const;
	void _update_results_count();
	void _update_matches_display();
	void _set_matches_color(bool in_found);
	void _reset_results();
	void _restart_search();

	void _reveal_match(Point2i in_position, int in_length);
	void _restrict_caret_to(Point2i in_position);
	int _replace_matches(const String &in_replacement, CodeEditorRules::ReplaceBounds &io_bounds);
	void _release_text_edit();

	void _show_search(bool in_with_replace, bool in_show_only);
	void _hide_bar();
	void _update_toggle_replace_button(bool in_replace_visible);

	void _editor_text_changed();
	void _search_options_changed(bool in_pressed);
	void _search_text_changed(const String &in_text);
	void _search_text_submitted(const String &in_text);
	void _replace_text_submitted(const String &in_text);
	void _replace_button_pressed();
	void _toggle_replace_pressed();

protected:
	void _notification(int in_what);

	void _update_flags(bool in_direction_backwards);

	bool _search(uint32_t in_flags_arg, int in_from_line, int in_from_col);

	void _replace();
	void _replace_all();

	static void register_members();

public:
	// The code editor reads these two to know when the matches must be counted again.
	bool needs_to_count_results = true;
	bool line_col_changed_for_result = false;

	String get_search_text() const;
	String get_replace_text() const;

	bool is_case_sensitive() const;
	bool is_whole_words() const;
	bool is_selection_only() const;

	void set_text_edit(CodeTextEditor *in_text_editor);

	void popup_search(bool in_show_only = false);
	void popup_replace();

	bool search_current();
	bool search_prev();
	bool search_next();

	FindReplaceBar();
};

typedef void (*CodeTextEditorCodeCompleteFunc)(void *in_ud, const String &in_code_arg, List<EditorLanguage::CompletionOption> *out_options, bool &out_forced);

class CodeTextEditor : public VBoxContainer {
	ORBLIT_CLASS(CodeTextEditor, VBoxContainer);

	CodeEdit *text_editor = nullptr;
	CodeSnippetTool *snippet_tool = nullptr;
	FindReplaceBar *find_replace_bar = nullptr;

	// The status bar under the text.
	HBoxContainer *status_bar = nullptr;
	RichTextLabel *error = nullptr;
	Button *error_button = nullptr;
	Button *warning_button = nullptr;
	MenuButton *zoom_button = nullptr;
	Button *line_and_col_button = nullptr;
	Label *indentation_txt = nullptr;
	int error_line;
	int error_column;

	// The breadcrumbs above the text follow the symbols of the text.
	HBoxContainer *breadcrumb_bar = nullptr;
	Timer *symbols_timer = nullptr;
	Vector<CodeSymbol> symbols;
	Vector<int> breadcrumb_chain;
	bool show_indent_guides = true;
	bool show_breadcrumbs = true;

	Timer *idle = nullptr;
	Timer *code_complete_timer = nullptr;
	int code_complete_timer_line = 0;
	float idle_time = 0.0f;
	float idle_time_with_errors = 0.0f;
	bool code_complete_enabled = true;

	float zoom_factor = 1.0f;
	// Set for a column with no room for the minimap or long lines.
	bool narrow_column = false;

	bool preview_navigation_change = false;
	Dictionary previous_state;

	Color completion_font_color;
	Color completion_string_color;
	Color completion_comment_color;
	Color completion_doc_comment_color;
	CodeTextEditorCodeCompleteFunc code_complete_func;
	void *code_complete_ud = nullptr;

	virtual void input(const Ref<InputEvent> &event) override;
	void _forward_find_shortcut(const Ref<InputEventKey> &in_key);
	void _text_editor_gui_input(const Ref<InputEvent> &in_event);

	void _build_status_bar();
	void _build_zoom_menu();
	void _connect_text_signals();

	void _update_text_editor_theme();
	void _update_font_ligatures();
	void _draw_indent_guides();

	void _queue_symbols_update();
	void _update_symbols();
	void _update_breadcrumbs();
	void _rebuild_breadcrumbs(const Vector<int> &in_chain);
	void _add_crumb(const String &in_text, int in_line);

	void _complete_request();
	Color _get_completion_color(const EditorLanguage::CompletionOption &in_option) const;
	Ref<Texture2D> _get_completion_icon(const EditorLanguage::CompletionOption &in_option);

	void _zoom_by_font_step(float in_direction);
	void _zoom_to(float in_zoom_factor);
	void _zoom_popup_id_pressed(int in_idx_arg);

	void _show_goto_popup_request();
	void _emit_request_save_new_history();

	void _update_error_content_height();
	void _error_button_pressed();
	void _warning_button_pressed();
	void _set_show_errors_panel(bool in_show);
	void _set_show_warnings_panel(bool in_show);
	void _error_pressed(const Ref<InputEvent> &in_event);

protected:
	bool is_errors_panel_opened = false;
	bool is_warnings_panel_opened = false;

	void _text_changed_idle_timeout();
	void _code_complete_timer_timeout();
	void _text_changed();
	void _line_col_changed();
	void _notification(int);
	static void register_members();

public:
	enum CaseStyle {
		UPPER,
		LOWER,
		CAPITALIZE,
	};

	// Edits of the lines, made on the save actions and the menu.
	void trim_trailing_whitespace();
	void trim_final_newlines();
	void insert_final_newline();
	void convert_case(CaseStyle in_case);
	void set_indent_using_spaces(bool in_use_spaces);

	/// Toggle inline comment on currently selected lines, or on current line if nothing is selected,
	/// by adding or removing comment delimiter
	void toggle_inline_comment(const String &delimiter);

	// Wraps long lines and drops the minimap, whatever the settings say.
	void fit_narrow_column();

	void toggle_bookmark();
	void goto_next_bookmark();
	void goto_prev_bookmark();
	void remove_all_bookmarks();

	// Moving the caret. The ones with history tell the navigation marker, so the user can go back.
	void adjust_viewport_to_caret();
	void center_viewport_to_caret();
	void center_viewport_to_caret_if_line_invisible(int in_line);
	void trigger_history_save_on_navigate();

	void goto_line_without_history(int in_line, int in_column = 0);
	void goto_line(int in_line, int in_column = 0);
	void goto_line_selection(int in_line, int in_begin, int in_end_arg);
	void goto_line_centered(int in_line, int in_column = 0);
	void goto_line_and_center_if_necessary(int in_line, int in_column = 0);
	void set_executing_line(int in_line);
	void clear_executing_line();

	Dictionary get_edit_state();
	void set_edit_state(const Dictionary &in_state_arg);
	Dictionary get_navigation_state();
	Dictionary get_previous_state();
	void store_previous_state();

	bool is_previewing_navigation_change() const;
	void set_preview_navigation_change(bool in_preview);

	void set_error_count(int in_error_count);
	void set_warning_count(int in_warning_count);
	void set_error(const String &in_error_arg);
	void set_error_pos(int in_line, int in_column);
	Point2i get_error_pos() const;
	/// Convert internal position into a user readable format. This means 1 is the first position and the column counts tabs with their tab width.
	Point2i get_pos_for_display(Point2i in_internal_position) const;

	void update_editor_settings();
	void update_line_and_column() { _line_col_changed(); }
	CodeEdit *get_text_editor() { return text_editor; }
	CodeSnippetTool *get_snippet_tool() { return snippet_tool; }
	FindReplaceBar *get_find_replace_bar() { return find_replace_bar; }
	void set_find_replace_bar(FindReplaceBar *in_bar);
	void remove_find_replace_bar();

	void set_zoom_factor(float in_zoom_factor);
	float get_zoom_factor();

	void set_code_complete_func(CodeTextEditorCodeCompleteFunc in_code_complete_func, void *in_ud);

	void validate_script();

	CodeTextEditor();
};

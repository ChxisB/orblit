/**************************************************************************/
/*  code_editor.h                                                         */

#pragma once

#include "core/object/editor_language.h"
#include "editor/widgets/code_symbols.h"
#include "scene/ui/box_container.h"
#include "scene/ui/code_edit.h"
#include "scene/ui/dialogs.h"

class Button;
class CheckBox;
class CodeSnippetTool;
class CodeTextEditor;
class Label;
class LineEdit;
class MenuButton;
class RichTextLabel;
class Timer;

class GotoLinePopup : public PopupPanel {
	ORBLIT_CLASS(GotoLinePopup, PopupPanel);

	Variant original_state;
	LineEdit *line_input = nullptr;
	CodeTextEditor *text_editor = nullptr;

	void _goto_line();
	void _submit();

protected:
	void _notification(int in_what);
	virtual void _input_from_window(const Ref<InputEvent> &in_event) override;

public:
	void popup_find_line(CodeTextEditor *in_text_editor);

	GotoLinePopup();
};

class FindReplaceBar : public HBoxContainer {
	ORBLIT_CLASS(FindReplaceBar, HBoxContainer);

	enum SearchMode {
		SEARCH_CURRENT,
		SEARCH_NEXT,
		SEARCH_PREV,
	};

	Button *toggle_replace_button = nullptr;
	LineEdit *search_text = nullptr;
	Label *matches_label = nullptr;
	Button *find_prev = nullptr;
	Button *find_next = nullptr;
	CheckBox *case_sensitive = nullptr;
	CheckBox *whole_words = nullptr;
	Button *hide_button = nullptr;

	LineEdit *replace_text = nullptr;
	Button *replace = nullptr;
	Button *replace_all = nullptr;
	CheckBox *selection_only = nullptr;

	HBoxContainer *hbc_button_replace = nullptr;
	HBoxContainer *hbc_option_replace = nullptr;

	CodeTextEditor *base_text_editor = nullptr;
	CodeEdit *text_editor = nullptr;

	uint32_t flags = 0;

	int result_line = 0;
	int result_col = 0;
	int results_count = -1;
	int results_count_to_current = -1;

	bool replace_all_mode = false;
	bool preserve_cursor = false;

	virtual void input(const Ref<InputEvent> &in_event) override;

	void _get_search_from(int &out_line_arg, int &out_col, SearchMode in_search_mode);
	void _update_results_count();
	void _update_matches_display();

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

	bool needs_to_count_results = true;
	bool line_col_changed_for_result = false;

	FindReplaceBar();
};

typedef void (*CodeTextEditorCodeCompleteFunc)(void *in_ud, const String &in_code_arg, List<EditorLanguage::CompletionOption> *out_options, bool &out_forced);

class CodeTextEditor : public VBoxContainer {
	ORBLIT_CLASS(CodeTextEditor, VBoxContainer);

	CodeEdit *text_editor = nullptr;
	FindReplaceBar *find_replace_bar = nullptr;
	CodeSnippetTool *snippet_tool = nullptr;
	HBoxContainer *status_bar = nullptr;

	Button *error_button = nullptr;
	Button *warning_button = nullptr;

	MenuButton *zoom_button = nullptr;
	Button *line_and_col_button = nullptr;
	Label *indentation_txt = nullptr;

	Timer *idle = nullptr;
	float idle_time = 0.0f;
	float idle_time_with_errors = 0.0f;
	bool code_complete_enabled = true;
	bool show_indent_guides = true;
	bool show_breadcrumbs = true;
	HBoxContainer *breadcrumb_bar = nullptr;
	Timer *symbols_timer = nullptr;
	Vector<CodeSymbol> symbols;
	Vector<int> breadcrumb_chain;
	Timer *code_complete_timer = nullptr;
	int code_complete_timer_line = 0;

	float zoom_factor = 1.0f;

	RichTextLabel *error = nullptr;
	int error_line;
	int error_column;

	bool preview_navigation_change = false;
	Dictionary previous_state;

	void _update_text_editor_theme();
	void _draw_indent_guides();
	void _queue_symbols_update();
	void _update_symbols();
	void _update_breadcrumbs();
	void _rebuild_breadcrumbs(const Vector<int> &in_chain);
	void _add_crumb(const String &in_text, int in_line);
	void _update_font_ligatures();
	void _complete_request();
	Ref<Texture2D> _get_completion_icon(const EditorLanguage::CompletionOption &in_option);

	virtual void input(const Ref<InputEvent> &event) override;
	void _text_editor_gui_input(const Ref<InputEvent> &in_event);

	Color completion_font_color;
	Color completion_string_color;
	Color completion_comment_color;
	Color completion_doc_comment_color;
	CodeTextEditorCodeCompleteFunc code_complete_func;
	void *code_complete_ud = nullptr;

	void _zoom_in();
	void _zoom_out();
	void _zoom_to(float in_zoom_factor);

	void _show_goto_popup_request();
	void _emit_request_save_new_history();

	void _update_error_content_height();

	void _error_button_pressed();
	void _warning_button_pressed();
	void _set_show_errors_panel(bool in_show);
	void _set_show_warnings_panel(bool in_show);
	void _error_pressed(const Ref<InputEvent> &in_event);

	void _zoom_popup_id_pressed(int in_idx_arg);

protected:
	void _text_changed_idle_timeout();
	void _code_complete_timer_timeout();
	void _text_changed();
	void _line_col_changed();
	void _notification(int);
	static void register_members();

	bool is_warnings_panel_opened = false;
	bool is_errors_panel_opened = false;

public:
	void trim_trailing_whitespace();
	void trim_final_newlines();
	void insert_final_newline();

	enum CaseStyle {
		UPPER,
		LOWER,
		CAPITALIZE,
	};
	void convert_case(CaseStyle in_case);

	void set_indent_using_spaces(bool in_use_spaces);

	/// Toggle inline comment on currently selected lines, or on current line if nothing is selected,
	/// by adding or removing comment delimiter
	void toggle_inline_comment(const String &delimiter);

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

	void update_editor_settings();
	void set_error(const String &in_error_arg);
	void set_error_pos(int in_line, int in_column);
	Point2i get_error_pos() const;
	/// Convert internal position into a user readable format. This means 1 is the first position and the column counts tabs with their tab width.
	Point2i get_pos_for_display(Point2i in_internal_position) const;
	void update_line_and_column() { _line_col_changed(); }
	CodeEdit *get_text_editor() { return text_editor; }
	CodeSnippetTool *get_snippet_tool() { return snippet_tool; }
	FindReplaceBar *get_find_replace_bar() { return find_replace_bar; }
	void set_find_replace_bar(FindReplaceBar *in_bar);
	void remove_find_replace_bar();

	void toggle_bookmark();
	void goto_next_bookmark();
	void goto_prev_bookmark();
	void remove_all_bookmarks();

	void set_zoom_factor(float in_zoom_factor);
	float get_zoom_factor();

	void set_code_complete_func(CodeTextEditorCodeCompleteFunc in_code_complete_func, void *in_ud);

	void validate_script();

	CodeTextEditor();
};

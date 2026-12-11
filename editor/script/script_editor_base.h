/**************************************************************************/
/*  script_editor_base.h                                                  */

#pragma once

#include "editor/widgets/code_editor.h"
#include "scene/ui/box_container.h"

class DocumentEditorContainer;
class EditorSyntaxHighlighter;
class MenuButton;
class VSplitContainer;

// One open document of the script editor: a text file, a script, a shader or a graph.
class ScriptEditorBase : public VBoxContainer {
	ORBLIT_CLASS(ScriptEditorBase, VBoxContainer);

protected:
	Ref<Resource> edited_res;

	static void register_members();

public:
	// The menus one kind of editor adds to the bar. They are shared by every document of that kind.
	class EditMenusBase : public HBoxContainer {
		ORBLIT_CLASS(EditMenusBase, HBoxContainer);

	protected:
		DocumentEditorContainer *document_editor_container = nullptr;

	public:
		virtual bool handles(ScriptEditorBase *in_seb) = 0;
	};

	struct EditedFileData {
		String path;
		uint64_t last_modified_time = -1;
	} edited_file_data;

	virtual void set_edited_resource(const Ref<Resource> &in_res) = 0;
	virtual Ref<Resource> get_edited_resource() const { return edited_res; }

	String get_document_name() const;
	virtual Ref<Texture2D> get_theme_icon();
	virtual String get_doc_url_path() { return "/"; }
	virtual bool show_members_overview() { return false; }

	virtual void apply_code() = 0;
	virtual void validate_script() = 0;
	virtual bool is_unsaved() = 0;
	virtual void tag_saved_version();

	virtual void ensure_focus() = 0;
	virtual Control *get_base_editor() const { return nullptr; }
	virtual void add_syntax_highlighter(Ref<EditorSyntaxHighlighter> in_highlighter) {}
};

typedef ScriptEditorBase *(*CreateScriptEditorFunc)(const Ref<Resource> &in_resource);

// A document edited as text, with the menus and commands every such editor has.
class TextEditorBase : public ScriptEditorBase {
	ORBLIT_CLASS(TextEditorBase, ScriptEditorBase);

protected:
	// Menu item ids. A submenu row gets its position as its id, and lookups by id take the first
	// match. So a value that changes can make a lookup find another row. Keep the numbers.
	enum {
		// Clipboard and history.
		EDIT_UNDO = 0,
		EDIT_REDO = 1,
		EDIT_CUT = 2,
		EDIT_COPY = 3,
		EDIT_PASTE = 4,
		EDIT_SELECT_ALL = 5,
		EDIT_EMOJI_AND_SYMBOL = 25,

		// Whole lines.
		EDIT_MOVE_LINE_UP = 10,
		EDIT_MOVE_LINE_DOWN = 11,
		EDIT_DELETE_LINE = 14,
		EDIT_JOIN_LINES = 15,
		EDIT_DUPLICATE_SELECTION = 16,
		EDIT_DUPLICATE_LINES = 17,

		// Indentation and whitespace.
		EDIT_INDENT = 12,
		EDIT_UNINDENT = 13,
		EDIT_CONVERT_INDENT_TO_SPACES = 8,
		EDIT_CONVERT_INDENT_TO_TABS = 9,
		EDIT_TRIM_TRAILING_WHITESAPCE = 6,
		EDIT_TRIM_FINAL_NEWLINES = 7,

		// Letter case.
		EDIT_TO_UPPERCASE = 18,
		EDIT_TO_LOWERCASE = 19,
		EDIT_CAPITALIZE = 20,

		// How lines are shown.
		EDIT_TOGGLE_FOLD_LINE = 21,
		EDIT_FOLD_ALL_LINES = 22,
		EDIT_UNFOLD_ALL_LINES = 24,
		EDIT_TOGGLE_WORD_WRAP = 23,

		// Snippets.
		EDIT_INSERT_SNIPPET = 26,
		EDIT_SAVE_SNIPPET = 27,

		// Finding and going to places.
		SEARCH_FIND = 28,
		SEARCH_FIND_NEXT = 29,
		SEARCH_FIND_PREV = 30,
		SEARCH_REPLACE = 31,
		SEARCH_IN_FILES = 32,
		REPLACE_IN_FILES = 34,
		SEARCH_GOTO_LINE = 33,

		// Bookmarks.
		BOOKMARK_TOGGLE = 35,
		BOOKMARK_GOTO_NEXT = 36,
		BOOKMARK_GOTO_PREV = 37,
		BOOKMARK_REMOVE_ALL = 38,

		// Where the ids of a subclass start.
		BASE_ENUM_COUNT = 39,
	};

	// The Edit, Search and Go To menus. Commands run on whichever text document is in front.
	class EditMenus : public EditMenusBase {
		ORBLIT_CLASS(EditMenus, EditMenusBase);

		void _build_edit_menu();
		void _build_search_menu();
		void _build_goto_menu();

	protected:
		MenuButton *edit_menu = nullptr;
		PopupMenu *edit_menu_line = nullptr;
		PopupMenu *edit_menu_fold = nullptr;
		PopupMenu *edit_menu_convert_indent = nullptr;
		PopupMenu *edit_menu_convert = nullptr;
		PopupMenu *highlighter_menu = nullptr;

		MenuButton *search_menu = nullptr;

		MenuButton *goto_menu = nullptr;
		PopupMenu *bookmarks_menu = nullptr;

		TextEditorBase *_get_active_editor();
		void _edit_option(int in_op);
		void _prepare_edit_menu();

		void _update_highlighter_menu();
		void _change_syntax_highlighter(int in_idx_arg);

		void _update_bookmark_list();
		void _bookmark_item_pressed(int in_idx_arg);
		// Adds a separator and one row for each of the lines, when there are any.
		static void _add_line_rows(PopupMenu *io_menu, const CodeEdit *in_text, const PackedInt32Array &in_lines);

	public:
		EditMenus(DocumentEditorContainer *in_document_editor_container);
	};

	static void _popup_move_item(int in_target_id, PopupMenu *out_popup, bool in_move_after = true, int in_idx_arg = -1) {
		int target_idx = out_popup->get_item_index(in_target_id) + in_move_after;
		if (target_idx >= 0 && target_idx < out_popup->get_item_count()) {
			out_popup->set_item_index(in_idx_arg, target_idx);
		}
	}

	CodeTextEditor *code_editor = nullptr;
	PopupMenu *context_menu = nullptr;
	GotoLinePopup *goto_line_popup = nullptr;
	LocalVector<Ref<EditorSyntaxHighlighter>> highlighters;

	bool editor_enabled = false;
	bool validation_success = true;
	bool was_unsaved = false;
	int previous_history_line = -1;

	virtual bool _edit_option(int in_op);
	void _focus_text_deferred();
	void _convert_case(CodeTextEditor::CaseStyle in_case) { code_editor->convert_case(in_case); }

	virtual void _text_edit_gui_input(const Ref<InputEvent> &in_ev);
	void _handle_right_click(const Ref<InputEventMouseButton> &in_click);
	void _open_context_menu_at_caret();
	virtual void _make_context_menu(bool in_selection, bool in_foldable, const Vector2 &in_position = Vector2(0, 0), bool in_show = true);
	void _show_context_menu(const Vector2 &in_position);

	virtual void _load_theme_settings();
	virtual void _validate_script();
	void _saved_update();

	// Goes to a place as one step of the navigation history.
	void _jump_to_line(int in_line);
	void _jump_to_bookmark(bool in_forward);
	void _emit_history_state(const StringName &in_signal);
	void _emit_request_save_new_history();
	void _emit_request_save_previous_state();
	void _restore_highlighter(const String &in_name);

public:
	virtual EditMenusBase *create_edit_menu(DocumentEditorContainer *in_document_editor_container) = 0;

	virtual void set_edited_resource(const Ref<Resource> &in_res) override;
	virtual void reload_text();
	virtual void enable_editor();

	virtual bool is_unsaved() override;
	virtual void tag_saved_version() override;
	virtual void validate_script() override;
	[[nodiscard]] bool get_validation_success() const { return validation_success; }

	virtual void add_syntax_highlighter(Ref<EditorSyntaxHighlighter> in_highlighter) override;
	virtual void set_syntax_highlighter(Ref<EditorSyntaxHighlighter> in_highlighter);
	virtual void set_tooltip_request_func(const Callable &in_toolip_callback);

	virtual Control *get_base_editor() const override;
	virtual CodeTextEditor *get_code_editor() const { return code_editor; }
	virtual void ensure_focus() override;
	virtual void update_settings();
	virtual void set_find_replace_bar(FindReplaceBar *in_bar);

	virtual void convert_indent();
	virtual void trim_trailing_whitespace();
	virtual void trim_final_newlines();
	virtual void insert_final_newline();

	virtual void goto_line(int in_line, int in_column = 0);
	virtual void goto_line_without_history(int in_line, int in_column = 0);
	virtual void goto_line_selection(int in_line, int in_begin, int in_end_arg);
	virtual void goto_line_centered(int in_line, int in_column = 0);
	virtual void goto_line_and_center_if_necessary(int in_line, int in_column = 0);
	virtual void trigger_history_save_on_navigate();
	virtual void set_executing_line(int in_line);
	virtual void clear_executing_line();

	virtual Variant get_edit_state();
	virtual void set_edit_state(const Variant &in_state_arg, bool in_grab_focus = true);
	virtual Variant get_navigation_state();

	TextEditorBase();
};

// A text editor for a language: completion, breakpoints and a warnings panel.
class CodeEditorBase : public TextEditorBase {
	ORBLIT_CLASS(CodeEditorBase, TextEditorBase);

	void _build_warnings_panel();
	void _goto_breakpoint(bool in_forward);

protected:
	enum {
		EDIT_COMPLETE = BASE_ENUM_COUNT,
		EDIT_TOGGLE_COMMENT,

		DEBUG_TOGGLE_BREAKPOINT,
		DEBUG_REMOVE_ALL_BREAKPOINTS,
		DEBUG_GOTO_NEXT_BREAKPOINT,
		DEBUG_GOTO_PREV_BREAKPOINT,

		CODE_ENUM_COUNT,
	};

	class EditMenusCEB : public EditMenus {
		ORBLIT_CLASS(EditMenusCEB, EditMenus);

	protected:
		PopupMenu *breakpoints_menu = nullptr;

		void _notification(int in_what);
		virtual void _update_breakpoint_list();
		void _breakpoint_item_pressed(int in_idx_arg);

	public:
		EditMenusCEB(DocumentEditorContainer *in_document_editor_container, String in_breakpoint_menu_name);
	};

	VSplitContainer *editor_box = nullptr;
	RichTextLabel *warnings_panel = nullptr;

	static void _code_complete_scripts(void *in_ud, const String &in_code_arg, List<EditorLanguage::CompletionOption> *out_options, bool &out_force);
	virtual void _code_complete_script(const String &in_code_arg, List<EditorLanguage::CompletionOption> *out_options, bool &out_force) = 0;

	virtual bool _edit_option(int in_op) override;
	virtual void _make_context_menu(bool in_selection, bool in_foldable, const Vector2 &in_position = Vector2(0, 0), bool in_show = true) override;

	virtual void _breakpoint_toggled(int in_row_arg) = 0;
	void _show_warnings_panel(bool in_show);
	virtual bool _warning_clicked(const Variant &in_line);

public:
	virtual bool show_members_overview() override { return true; }

	virtual Vector<String> get_functions() { return Vector<String>(); }

	virtual PackedInt32Array get_breakpoints() { return PackedInt32Array(); }
	virtual void set_breakpoint(int in_line, bool in_enabled);
	virtual void clear_breakpoints() {}

	CodeEditorBase();
};

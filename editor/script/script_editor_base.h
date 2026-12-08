/**************************************************************************/
/*  script_editor_base.h                                                  */

#pragma once

#include "editor/widgets/code_editor.h"
#include "scene/ui/box_container.h"

class EditorSyntaxHighlighter;
class MenuButton;
class VSplitContainer;
class DocumentEditorContainer;

class ScriptEditorBase : public VBoxContainer {
	ORBLIT_CLASS(ScriptEditorBase, VBoxContainer);

protected:
	Ref<Resource> edited_res;

	static void register_members();

public:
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

	String get_document_name() const;
	virtual String get_doc_url_path() { return "/"; }
	virtual Ref<Texture2D> get_theme_icon();

	virtual bool show_members_overview() { return false; }

	virtual void ensure_focus() = 0;

	virtual void set_edited_resource(const Ref<Resource> &in_res) = 0;
	virtual Ref<Resource> get_edited_resource() const { return edited_res; }

	virtual void apply_code() = 0;
	virtual void validate_script() = 0;
	virtual bool is_unsaved() = 0;
	virtual void tag_saved_version();

	virtual void add_syntax_highlighter(Ref<EditorSyntaxHighlighter> in_highlighter) {}
	virtual Control *get_base_editor() const { return nullptr; }
};

typedef ScriptEditorBase *(*CreateScriptEditorFunc)(const Ref<Resource> &in_resource);

class TextEditorBase : public ScriptEditorBase {
	ORBLIT_CLASS(TextEditorBase, ScriptEditorBase);

protected:
	enum {
		EDIT_UNDO,
		EDIT_REDO,
		EDIT_CUT,
		EDIT_COPY,
		EDIT_PASTE,
		EDIT_SELECT_ALL,
		EDIT_TRIM_TRAILING_WHITESAPCE,
		EDIT_TRIM_FINAL_NEWLINES,
		EDIT_CONVERT_INDENT_TO_SPACES,
		EDIT_CONVERT_INDENT_TO_TABS,
		EDIT_MOVE_LINE_UP,
		EDIT_MOVE_LINE_DOWN,
		EDIT_INDENT,
		EDIT_UNINDENT,
		EDIT_DELETE_LINE,
		EDIT_JOIN_LINES,
		EDIT_DUPLICATE_SELECTION,
		EDIT_DUPLICATE_LINES,
		EDIT_TO_UPPERCASE,
		EDIT_TO_LOWERCASE,
		EDIT_CAPITALIZE,
		EDIT_TOGGLE_FOLD_LINE,
		EDIT_FOLD_ALL_LINES,
		EDIT_TOGGLE_WORD_WRAP,
		EDIT_UNFOLD_ALL_LINES,
		EDIT_EMOJI_AND_SYMBOL,
		EDIT_INSERT_SNIPPET,
		EDIT_SAVE_SNIPPET,

		SEARCH_FIND,
		SEARCH_FIND_NEXT,
		SEARCH_FIND_PREV,
		SEARCH_REPLACE,
		SEARCH_IN_FILES,
		SEARCH_GOTO_LINE,

		REPLACE_IN_FILES,

		BOOKMARK_TOGGLE,
		BOOKMARK_GOTO_NEXT,
		BOOKMARK_GOTO_PREV,
		BOOKMARK_REMOVE_ALL,

		BASE_ENUM_COUNT,
	};

	class EditMenus : public EditMenusBase {
		ORBLIT_CLASS(EditMenus, EditMenusBase);

	protected:
		MenuButton *edit_menu = nullptr;
		MenuButton *search_menu = nullptr;
		MenuButton *goto_menu = nullptr;
		PopupMenu *bookmarks_menu = nullptr;
		PopupMenu *highlighter_menu = nullptr;

		PopupMenu *edit_menu_line = nullptr;
		PopupMenu *edit_menu_fold = nullptr;
		PopupMenu *edit_menu_convert_indent = nullptr;
		PopupMenu *edit_menu_convert = nullptr;

		TextEditorBase *_get_active_editor();
		void _edit_option(int in_op);
		void _prepare_edit_menu();
		void _update_highlighter_menu();
		void _change_syntax_highlighter(int in_idx_arg);
		void _update_bookmark_list();
		void _bookmark_item_pressed(int in_idx_arg);

	public:
		EditMenus(DocumentEditorContainer *in_document_editor_container);
	};

	static void _popup_move_item(int in_target_id, PopupMenu *out_popup, bool in_move_after = true, int in_idx_arg = -1) {
		int target_idx = out_popup->get_item_index(in_target_id) + in_move_after;
		if (target_idx >= 0 && target_idx < out_popup->get_item_count()) {
			out_popup->set_item_index(in_idx_arg, target_idx);
		}
	}

	bool validation_success = true;
	bool was_unsaved = false;

	bool editor_enabled = false;
	CodeTextEditor *code_editor = nullptr;

	GotoLinePopup *goto_line_popup = nullptr;

	LocalVector<Ref<EditorSyntaxHighlighter>> highlighters;

	PopupMenu *context_menu = nullptr;

	virtual void _make_context_menu(bool in_selection, bool in_foldable, const Vector2 &in_position = Vector2(0, 0), bool in_show = true);
	void _show_context_menu(const Vector2 &in_position);

	virtual void _text_edit_gui_input(const Ref<InputEvent> &in_ev);
	virtual bool _edit_option(int in_op);

	virtual void _load_theme_settings();
	virtual void _validate_script();
	void _saved_update();

	void _convert_case(CodeTextEditor::CaseStyle in_case) { code_editor->convert_case(in_case); }

	int previous_history_line = -1;
	void _emit_request_save_new_history();
	void _emit_request_save_previous_state();

public:
	virtual void add_syntax_highlighter(Ref<EditorSyntaxHighlighter> in_highlighter) override;
	virtual void set_syntax_highlighter(Ref<EditorSyntaxHighlighter> in_highlighter);

	virtual void set_edited_resource(const Ref<Resource> &in_res) override;

	virtual bool is_unsaved() override;
	virtual void tag_saved_version() override;

	virtual void reload_text();
	virtual void enable_editor();

	virtual EditMenusBase *create_edit_menu(DocumentEditorContainer *in_document_editor_container) = 0;

	virtual Control *get_base_editor() const override { return code_editor->get_text_editor(); }
	virtual CodeTextEditor *get_code_editor() const { return code_editor; }

	virtual void set_tooltip_request_func(const Callable &in_toolip_callback);

	virtual void ensure_focus() override { code_editor->get_text_editor()->grab_focus(); }
	virtual void convert_indent() { code_editor->get_text_editor()->convert_indent(); }

	virtual void trim_trailing_whitespace() { code_editor->trim_trailing_whitespace(); }
	virtual void trim_final_newlines() { code_editor->trim_final_newlines(); }
	virtual void insert_final_newline() { code_editor->insert_final_newline(); }

	virtual void goto_line_without_history(int in_line, int in_column = 0) { code_editor->goto_line_without_history(in_line, in_column); }
	virtual void goto_line(int in_line, int in_column = 0) { code_editor->goto_line(in_line, in_column); }
	virtual void goto_line_selection(int in_line, int in_begin, int in_end_arg) { code_editor->goto_line_selection(in_line, in_begin, in_end_arg); }
	virtual void goto_line_centered(int in_line, int in_column = 0) { code_editor->goto_line_centered(in_line, in_column); }
	virtual void goto_line_and_center_if_necessary(int in_line, int in_column = 0) { code_editor->goto_line_and_center_if_necessary(in_line, in_column); }
	virtual void trigger_history_save_on_navigate() { code_editor->trigger_history_save_on_navigate(); }
	virtual void set_executing_line(int in_line) { code_editor->set_executing_line(in_line); }
	virtual void clear_executing_line() { code_editor->clear_executing_line(); }

	virtual Variant get_edit_state() { return code_editor->get_edit_state(); }
	virtual void set_edit_state(const Variant &in_state_arg, bool in_grab_focus = true);
	virtual Variant get_navigation_state() { return code_editor->get_navigation_state(); }

	virtual void update_settings() { code_editor->update_editor_settings(); }
	virtual void set_find_replace_bar(FindReplaceBar *in_bar) { code_editor->set_find_replace_bar(in_bar); }

	virtual void validate_script() override { code_editor->validate_script(); }
	bool get_validation_success() { return validation_success; }

	TextEditorBase();
	~TextEditorBase();
};

class CodeEditorBase : public TextEditorBase {
	ORBLIT_CLASS(CodeEditorBase, TextEditorBase);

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

		virtual void _update_breakpoint_list();
		void _breakpoint_item_pressed(int in_idx_arg);

		void _notification(int in_what);

	public:
		EditMenusCEB(DocumentEditorContainer *in_document_editor_container, String in_breakpoint_menu_name);
	};

	VSplitContainer *editor_box = nullptr;
	RichTextLabel *warnings_panel = nullptr;

	static void _code_complete_scripts(void *in_ud, const String &in_code_arg, List<EditorLanguage::CompletionOption> *out_options, bool &out_force);
	virtual void _code_complete_script(const String &in_code_arg, List<EditorLanguage::CompletionOption> *out_options, bool &out_force) = 0;

	void _show_warnings_panel(bool in_show);
	virtual bool _warning_clicked(const Variant &in_line);

	virtual void _make_context_menu(bool in_selection, bool in_foldable, const Vector2 &in_position = Vector2(0, 0), bool in_show = true) override;

	virtual bool _edit_option(int in_op) override;

	virtual void _breakpoint_toggled(int in_row_arg) = 0;

public:
	virtual bool show_members_overview() override { return true; }

	virtual Vector<String> get_functions() { return Vector<String>(); }

	virtual PackedInt32Array get_breakpoints() { return PackedInt32Array(); }
	virtual void set_breakpoint(int in_line, bool in_enabled);
	virtual void clear_breakpoints() {}

	CodeEditorBase();
};

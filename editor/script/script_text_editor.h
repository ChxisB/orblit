/**************************************************************************/
/*  script_text_editor.h                                                  */

#pragma once

#include "core/object/editor_language.h"
#include "editor/script/script_editor_base.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/widgets/code_editor.h"
#include "scene/ui/dialogs.h"

class ColorPicker;
class OptionButton;
class RichTextLabel;
class Tree;

// Lists the nodes that connect a signal to one method of the script.
class ConnectionInfoDialog : public AcceptDialog {
	ORBLIT_CLASS(ConnectionInfoDialog, AcceptDialog);

	virtual void ok_pressed() override;

	Tree *tree = nullptr;
	Label *method = nullptr;

public:
	ConnectionInfoDialog();

	void popup_connections(const String &in_method, const Vector<Entity *> &in_nodes);
};

class ScriptTextEditor : public CodeEditorBase {
	ORBLIT_CLASS(ScriptTextEditor, CodeEditorBase);

	// Ids of the menu items that this editor adds to the ones of the code editor.
	enum {
		LOOKUP_SYMBOL = CODE_ENUM_COUNT,
		RENAME_SYMBOL,
		SHOW_TOOLTIP_AT_CARET,
		HELP_CONTEXTUAL,
		SEARCH_LOCATE_FUNCTION,
		EDIT_PICK_COLOR,
		EDIT_AUTO_INDENT,
		EDIT_CREATE_CODE_REGION,
		EDIT_EVALUATE,
	};

	class EditMenusScTE : public EditMenusCEB {
		ORBLIT_CLASS(EditMenusScTE, EditMenusCEB);

	protected:
		void _update_breakpoint_list() override;

	public:
		EditMenusScTE(DocumentEditorContainer *in_document_editor_container);

		virtual bool handles(ScriptEditorBase *in_seb) override { return Object::cast_to<ScriptTextEditor>(in_seb); }
	};

	// What the last check of the script found.
	struct Findings {
		List<EditorLanguage::Warning> warnings;
		List<EditorLanguage::ScriptError> errors;
		HashMap<String, List<EditorLanguage::ScriptError>> errors_in_other_scripts;
		HashSet<int> safe_lines;
		List<Connection> missing_connections;
	};

	// The picker that opens on a Color literal, and the literal it edits.
	struct InlineColor {
		int line = -1;
		int start = -1;
		int end = -1;
		PopupPanel *popup = nullptr;
		ColorPicker *picker = nullptr;
		OptionButton *forms = nullptr;
		Ref<Texture2D> checker;
	};

	// Colors that follow the editor settings. White is the value before the first load.
	struct Palette {
		Color number = Color(1, 1, 1);
		Color safe_number = Color(1, 1, 1);
		Color marked_line = Color(1, 1, 1);
		Color warning_line = Color(1, 1, 1);
		Color folded_region = Color(1, 1, 1);
		Color warning_underline = Color(1, 1, 1);
		Color error_underline = Color(1, 1, 1);
	};

	// Where a drop lands, and which keys were held for it.
	struct DropRequest {
		int line = 0;
		int column = 0;
		int selection = -1;
		bool on_empty_line = false;
		bool as_member = false;
		bool as_export = false;
		bool as_uid = false;
	};

	// An export variable that a drop declared. It is set on the node once the script compiles.
	struct DraggedExport {
		ObjectID obj_id;
		String class_name;
		String variable_name;
		Variant value;
	};

	struct SymbolMenuState {
		bool open_docs = false;
		bool allow_rename = false;
	};

	struct MenuState {
		bool selection = false;
		bool color = false;
		bool foldable = false;
		bool open_docs = false;
		bool allow_rename = false;
		Vector2 position;
	};

	Variant pending_state;
	bool theme_loaded = false;
	int connection_gutter = -1;
	int line_number_gutter = -1;

	Palette palette;
	Findings findings;
	Vector<String> functions;
	InlineColor inline_color;
	LocalVector<DraggedExport> pending_dragged_exports;

	RichTextLabel *errors_panel = nullptr;
	Label *drag_info_label = nullptr;
	ScriptEditorQuickOpen *quick_open = nullptr;
	ConnectionInfoDialog *connection_info_dialog = nullptr;
	Timer *hover_tooltip_timer = nullptr;
	Point2i hover_tooltip_pos;

	CodeEdit *_edit() const { return code_editor->get_text_editor(); }

	static ScriptEditorBase *create_editor(const Ref<Resource> &in_resource);

	void _build_connection_gutter();
	void _build_errors_panel();
	void _build_drag_info_label();
	void _build_hover_timer();
	void _build_inline_color_picker();
	void _enable_code_editor();
	void _refresh_code_font();
	void _script_res_changed();
	void _apply_pending_state();
	void _assign_pending_exports();
	void _on_translation_changed();
	void _on_theme_changed();
	void _apply_project_settings();
	void _select_syntax_highlighter(const String &in_name);

	// Colors and delimiters of the theme.
	void _adopt_line_colors();
	void _adopt_underline_colors();
	void _style_drag_info();

	// Scene nodes that use the script.
	static Entity *_find_node_with_script(Entity *in_root, Entity *in_at, const Ref<Script> &in_script);
	static void _gather_nodes_with_script(Entity *in_root, Entity *in_at, const Ref<Script> &in_script, Vector<Entity *> &out_nodes);
	static Entity *_find_script_owner(Entity *in_at, const Ref<Script> &in_script);
	Entity *_scene_node_using_script() const;

	// Marks in the connection gutter.
	int _line_of_function(const StringName &in_name) const;
	void _clear_connection_gutter();
	void _mark_slot(const Connection &in_connection, const Ref<Script> &in_script, HashSet<StringName> &io_marked);
	void _mark_override(int in_line, const StringName &in_name, const String &in_base);
	void _mark_override_methods(const Ref<Script> &in_script);
	void _show_connections_of(const String &in_method);
	void _open_overridden(const String &in_base, const String &in_method);

	// Errors and warnings.
	void _accept_valid_script(const String &in_text, const Ref<Script> &in_script, const List<String> &in_entries);
	void _reject_invalid_script(const String &in_script_path);
	void _refresh_findings_views();
	void _set_aside_foreign_errors(const String &in_script_path);
	void _show_first_error();
	bool _write_missing_connections();
	void _write_script_warnings();
	void _write_errors_of_this_script();
	void _write_errors_of_other_scripts();
	void _color_line_numbers();
	void _mark_warning_ranges(CodeEdit *in_edit);
	void _mark_error_ranges(CodeEdit *in_edit);

	// Symbols.
	void _open_lookup_target(EditorLanguage::LookupResult &io_result);
	void _follow_symbol(const String &in_symbol, int in_row_arg, int in_column);
	String _diagnostics_text_at(int in_row_arg, int in_column);
	String _doc_symbol_at(const String &in_symbol, int in_row_arg, int in_column);

	// Drops.
	void _set_drop_info_text(const Dictionary &in_info) const;
	DropRequest _read_drop_request(const Point2 &in_point) const;
	String _text_for_resource_drop(Dictionary &in_data, const DropRequest &in_request);
	String _text_for_file_drop(Dictionary &in_data, const DropRequest &in_request);
	String _text_for_node_drop(Dictionary &in_data, const DropRequest &in_request, bool &out_new_line_first);
	String _onready_text(const Array &in_nodes, Entity *in_script_node, const DropRequest &in_request, bool &out_new_line_first);
	String _export_text(const Array &in_nodes);
	String _path_list_text(const Array &in_nodes, Entity *in_script_node);
	void _insert_dropped_text(const DropRequest &in_request, const String &in_text, bool in_new_line_first);
	Vector<ObjectID> _get_objects_for_export_assignment() const;
	String _get_dropped_resource_as_exported_member(const Ref<Resource> &in_resource, const Vector<ObjectID> &in_script_instance_obj_ids);
	bool _assign_dragged_export(const DraggedExport &in_export, bool &out_assigned);
	void _assign_dragged_export_variables();

	// Edit options and the context menu.
	bool _option_returns_focus(int in_op) const;
	void _auto_indent();
	void _evaluate_selection();
	String _symbol_at_caret(bool in_prefer_selection) const;
	void _rename_symbol_at_caret();
	void _request_help_at_caret();
	void _lookup_symbol_at_caret();
	void _edit_option_of_plugin(int in_op);
	bool _menu_position_for(const Ref<InputEvent> &in_event, Point2 &out_position);
	void _restart_hover_timer(const Point2 &in_mouse);
	int _caret_for_context_menu(int in_line, int in_column);
	SymbolMenuState _symbol_menu_state(const String &in_word);
	bool _aim_picker_at(int in_line, int in_column, const Point2 &in_menu_position);
	void _open_context_menu(const Point2 &in_position);
	void _add_selection_menu_items();
	void _add_symbol_menu_items(const MenuState &in_state);
	void _make_ste_context_menu(const MenuState &in_state);
	Dictionary _get_context_data() const;
	void _on_hover_tooltip_timer_timeout();

	void _edit_option_toggle_inline_comment();
	void _on_mouse_exited();
	void _on_caret_moved();

protected:
	virtual void _breakpoint_toggled(int in_row_arg) override;
	virtual void _code_complete_script(const String &in_code_arg, List<EditorLanguage::CompletionOption> *out_options, bool &out_force) override;
	virtual bool _warning_clicked(const Variant &in_line) override;
	virtual void _text_edit_gui_input(const Ref<InputEvent> &in_ev) override;
	virtual bool _edit_option(int in_op) override;
	virtual void _load_theme_settings() override;
	virtual void _validate_script() override;

	void _notification(int in_what);

	void _update_warnings();
	void _update_errors();
	void _update_background_color();
	void _set_theme_for_script();
	void _show_errors_panel(bool in_show);
	void _error_clicked(const Variant &in_line);

	void _update_gutter_indexes();
	void _gutter_clicked(int in_line, int in_gutter);
	void _goto_line(int in_line);
	String _get_absolute_path(const String &rel_path);

	bool _is_valid_color_info(const Dictionary &in_info);
	Array _inline_object_parse(const String &in_text);
	void _inline_object_draw(const Dictionary &in_info, const Rect2 &in_rect_arg);
	void _inline_object_handle_click(const Dictionary &in_info, const Rect2 &in_rect_arg);
	Point2i _picker_position_for(const Rect2 &in_text_rect) const;
	void _open_picker();
	void _picker_color_changed(const Color &in_color);
	void _update_color_constructor_options();
	void _update_color_text();

	void _lookup_symbol(const String &in_symbol, int in_row_arg, int in_column);
	void _validate_symbol(const String &in_symbol);
	void _show_symbol_tooltip(const String &in_symbol, int in_row_arg, int in_column, bool in_shortcut = false);

	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

public:
	ScriptTextEditor();
	~ScriptTextEditor();

	static void register_editor();

	virtual void apply_code() override;
	virtual void set_edited_resource(const Ref<Resource> &in_res) override;
	virtual void enable_editor() override;
	virtual Vector<String> get_functions() override;
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;
	virtual void update_settings() override;
	virtual void add_callback(const String &in_function, const PackedStringArray &in_args);

	virtual EditMenusBase *create_edit_menu(DocumentEditorContainer *in_document_editor_container) override { return heap_new(EditMenusScTE(in_document_editor_container)); }

	virtual Ref<Texture2D> get_theme_icon() override;

	virtual Variant get_edit_state() override;
	virtual void set_edit_state(const Variant &in_state_arg, bool in_grab_focus = true) override;

	virtual PackedInt32Array get_breakpoints() override;
	virtual void clear_breakpoints() override;

	void _update_connected_methods();

	Variant get_previous_state();
	void store_previous_state();
};

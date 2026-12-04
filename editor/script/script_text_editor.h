/**************************************************************************/
/*  script_text_editor.h                                                  */

#pragma once

#include "core/object/editor_language.h"
#include "editor/script/script_editor_base.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/widgets/code_editor.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/option_button.h"
#include "scene/ui/tree.h"

class RichTextLabel;

class ConnectionInfoDialog : public AcceptDialog {
	ORBLIT_CLASS(ConnectionInfoDialog, AcceptDialog);

	Label *method = nullptr;
	Tree *tree = nullptr;

	virtual void ok_pressed() override;

public:
	void popup_connections(const String &in_method, const Vector<Entity *> &in_nodes);

	ConnectionInfoDialog();
};

class ScriptTextEditor : public CodeEditorBase {
	ORBLIT_CLASS(ScriptTextEditor, CodeEditorBase);

	Variant pending_state;

	RichTextLabel *errors_panel = nullptr;
	Label *drag_info_label = nullptr;

	Vector<String> functions;
	List<EditorLanguage::Warning> warnings;
	List<EditorLanguage::ScriptError> errors;
	HashMap<String, List<EditorLanguage::ScriptError>> depended_errors;
	HashSet<int> safe_lines;

	List<Connection> missing_connections;

	int inline_color_line = -1;
	int inline_color_start = -1;
	int inline_color_end = -1;
	PopupPanel *inline_color_popup = nullptr;
	ColorPicker *inline_color_picker = nullptr;
	OptionButton *inline_color_options = nullptr;
	Ref<Texture2D> color_alpha_texture;

	ScriptEditorQuickOpen *quick_open = nullptr;
	ConnectionInfoDialog *connection_info_dialog = nullptr;

	int connection_gutter = -1;
	void _gutter_clicked(int in_line, int in_gutter);
	void _update_gutter_indexes();

	int line_number_gutter = -1;
	Color default_line_number_color = Color(1, 1, 1);
	Color safe_line_number_color = Color(1, 1, 1);

	Color marked_line_color = Color(1, 1, 1);
	Color warning_line_color = Color(1, 1, 1);
	Color folded_code_region_color = Color(1, 1, 1);

	Color warning_underline_color = Color(1, 1, 1);
	Color error_underline_color = Color(1, 1, 1);

	bool theme_loaded = false;

	enum {
		EDIT_AUTO_INDENT = CODE_ENUM_COUNT,
		EDIT_PICK_COLOR,
		EDIT_EVALUATE,
		EDIT_CREATE_CODE_REGION,

		SEARCH_LOCATE_FUNCTION,

		SHOW_TOOLTIP_AT_CARET,
		HELP_CONTEXTUAL,
		LOOKUP_SYMBOL,
		RENAME_SYMBOL,
	};

	class EditMenusScTE : public EditMenusCEB {
		ORBLIT_CLASS(EditMenusScTE, EditMenusCEB);

	protected:
		void _update_breakpoint_list() override;

	public:
		virtual bool handles(ScriptEditorBase *in_seb) override { return Object::cast_to<ScriptTextEditor>(in_seb); }

		EditMenusScTE(DocumentEditorContainer *in_document_editor_container);
	};

	void _script_res_changed();
	void _enable_code_editor();

	struct DraggedExport {
		ObjectID obj_id;
		String variable_name;
		Variant value;
		String class_name;
	};

	LocalVector<DraggedExport> pending_dragged_exports;
	Vector<ObjectID> _get_objects_for_export_assignment() const;
	String _get_dropped_resource_as_exported_member(const Ref<Resource> &in_resource, const Vector<ObjectID> &in_script_instance_obj_ids);
	void _assign_dragged_export_variables();

	Timer *hover_tooltip_timer = nullptr;
	Point2i hover_tooltip_pos;
	void _on_hover_tooltip_timer_timeout();
	void _apply_project_settings();
	static bool _is_line_col_in_range(int in_line, int in_column, int in_from_line, int in_from_column, int in_to_line, int in_to_column) {
		// TODO: Duplicate of logic from TextEdit::_is_line_col_in_range, minus the include_edges logic.
		// At some point, this function should probably be unified.
		return (in_line >= in_from_line && in_line <= in_to_line && (in_line > in_from_line || in_column >= in_from_column) && (in_line < in_to_line || in_column <= in_to_column));
	}

	static ScriptEditorBase *create_editor(const Ref<Resource> &in_resource);

protected:
	virtual void _breakpoint_toggled(int in_row_arg) override;

	void _on_caret_moved();

	void _update_warnings();
	void _update_errors();

	virtual void _code_complete_script(const String &in_code_arg, List<EditorLanguage::CompletionOption> *out_options, bool &out_force) override;

	void _set_theme_for_script();
	void _show_errors_panel(bool in_show);
	void _error_clicked(const Variant &in_line);
	virtual bool _warning_clicked(const Variant &in_line) override;
	void _on_mouse_exited();

	bool _is_valid_color_info(const Dictionary &in_info);
	Array _inline_object_parse(const String &in_text);
	void _inline_object_draw(const Dictionary &in_info, const Rect2 &in_rect_arg);
	void _inline_object_handle_click(const Dictionary &in_info, const Rect2 &in_rect_arg);
	void _open_picker();
	void _picker_color_changed(const Color &in_color);
	void _update_color_constructor_options();
	void _update_background_color();
	void _update_color_text();

	void _notification(int in_what);

	void _edit_option_toggle_inline_comment();

	void _lookup_symbol(const String &in_symbol, int in_row_arg, int in_column);
	void _validate_symbol(const String &in_symbol);

	void _show_symbol_tooltip(const String &in_symbol, int in_row_arg, int in_column, bool in_shortcut = false);

	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

	void _set_drop_info_text(const Dictionary &in_info) const;

	String _get_absolute_path(const String &rel_path);

	void _goto_line(int in_line);

	void _make_ste_context_menu(bool in_selection, bool in_color, bool in_foldable, bool in_open_docs, bool in_allow_rename, const Vector2 &in_pos_arg);
	Dictionary _get_context_data() const;

	virtual void _text_edit_gui_input(const Ref<InputEvent> &in_ev) override;
	virtual bool _edit_option(int in_op) override;

	virtual void _load_theme_settings() override;
	virtual void _validate_script() override;

public:
	void _update_connected_methods();

	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

	virtual void apply_code() override;
	virtual void set_edited_resource(const Ref<Resource> &in_res) override;
	virtual void enable_editor() override;
	virtual Vector<String> get_functions() override;

	virtual EditMenusBase *create_edit_menu(DocumentEditorContainer *in_document_editor_container) override { return heap_new(EditMenusScTE(in_document_editor_container)); }

	virtual Ref<Texture2D> get_theme_icon() override;

	virtual Variant get_edit_state() override;
	virtual void set_edit_state(const Variant &in_state_arg, bool in_grab_focus = true) override;

	virtual PackedInt32Array get_breakpoints() override;
	virtual void clear_breakpoints() override;

	virtual void add_callback(const String &in_function, const PackedStringArray &in_args);
	virtual void update_settings() override;

	static void register_editor();

	Variant get_previous_state();
	void store_previous_state();

	ScriptTextEditor();
	~ScriptTextEditor();
};

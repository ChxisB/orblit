/**************************************************************************/
/*  shader_text_editor.h                                                  */

#pragma once

#include "editor/script/script_editor_base.h"
#include "systems/rendering/shader_warnings.h"

class EditorShaderStepsPanel;
class MaterialEditor;
class Environment;
class ShaderMaterial;
class Timer;
class TextureRect;
class StyleBoxFlat;
class Shader;
class ShaderInclude;

class TextShaderPreview : public VBoxContainer {
	ORBLIT_CLASS(TextShaderPreview, VBoxContainer);

	static constexpr int BUTTON_SIZE = 32;

private:
	PanelContainer *panel = nullptr;
	Ref<StyleBoxFlat> panel_style;
	Control *surface_hover = nullptr;
	Button *goto_button = nullptr;
	Button *delete_button = nullptr;
	MarginContainer *surface_container = nullptr;
	MaterialEditor *surface = nullptr;
	Ref<ShaderMaterial> shader_material;
	Ref<Environment> env;
	MarginContainer *error_container = nullptr;
	TextureRect *error_icon = nullptr;
	Label *error_label = nullptr;

	int line = -1;
	bool in_comment = false;
	bool hovered = false;

	static HashMap<String, String> spatial_assignments;
	static HashMap<String, String> canvas_assignments;
	static HashMap<String, String> builtin_spatial_types;
	static HashMap<String, String> builtin_canvas_types;

	String _get_enclosing_function(const PackedStringArray &in_lines, int in_line) const;
	bool _is_inside_loop(const PackedStringArray &in_lines, int in_line) const;
	bool _find_statement(const PackedStringArray &in_lines, int in_line, String &out_var_name, int &out_start, int &out_end_arg) const;
	String _find_var_type(const PackedStringArray &in_lines, const String &in_var_name, int in_line, bool in_mode_3d);
	bool _match_uniforms(const Ref<ShaderMaterial> &in_source, const Ref<ShaderMaterial> &in_target) const;
	void _sync_shader_parameters(const Ref<ShaderMaterial> &in_source, Ref<ShaderMaterial> &in_target);
	void _reset_shader_parameters(Ref<ShaderMaterial> &in_target);
	void _show_error(const String &in_error_arg);
	void _goto_pressed();
	void _delete_pressed();
	void _on_hover_enter();
	void _on_hover_exit();
	Ref<ShaderMaterial> _get_source_material() const;

protected:
	static void register_members();
	void _notification(int in_what);

public:
	void set_shader_code(const String &in_code_arg, int in_line, bool in_in_comment);
	void show_shader_compile_error();
	void recompile(const String &in_code_arg);
	void sync_shader_parameters();
	void update_panel_color(const Color &in_color);
	PanelContainer *get_panel_container() const;
	Control *get_hover_control() const;

	bool is_hovered() const { return hovered; }

	TextShaderPreview();
};

class TextShaderPreviewLineLayer : public Control {
	ORBLIT_CLASS(TextShaderPreviewLineLayer, Control);

private:
	Color line_color;
	HashMap<int, TextShaderPreview *> *previews = nullptr;
	ScrollContainer *scroll_container = nullptr;
	CodeEdit *code_editor = nullptr;

protected:
	void _notification(int in_what);

public:
	void set_previews(HashMap<int, TextShaderPreview *> &in_previews);
	void set_code_editor(CodeEdit *in_code_editor);
	void set_scroll_container(ScrollContainer *in_scroll_container);

	TextShaderPreviewLineLayer();
};

class ShaderTextEditor : public CodeEditorBase {
	ORBLIT_CLASS(ShaderTextEditor, CodeEditorBase);

	static ScriptEditorBase *create_editor(const Ref<Resource> &in_resource);

	HashMap<int, TextShaderPreview *> previews;
	TextShaderPreviewLineLayer *preview_line_layer = nullptr;
	PanelContainer *preview_panel = nullptr;
	VBoxContainer *preview_box = nullptr;
	VBoxContainer *preview_vbox = nullptr;
	Timer *preview_timer = nullptr;
	ScrollContainer *preview_sbox = nullptr;
	Button *update_params_btn = nullptr;
	Button *remove_all_btn = nullptr;
	EditorShaderStepsPanel *steps_panel = nullptr;

	bool pending_update_shader_previews = false;

	Error last_compile_result = Error::OK;

	void _check_shader_mode();

	virtual bool _edit_option(int in_option) override;

	void _update_warning_panel();
	void _update_warnings(bool in_validate);

	bool dependencies_changed = true;

	Color marked_line_color = Color(1, 1, 1);

	struct WarningsComparator {
		_ALWAYS_INLINE_ bool operator()(const ShaderWarning &in_a_arg, const ShaderWarning &in_b_arg) const { return (in_a_arg.get_line() < in_b_arg.get_line()); }
	};

	List<ShaderWarning> warnings;

	String previous_name;
	bool block_shader_changed = false;
	void _shader_changed();

	void _focus_preview_line(int in_line);
	void _toggle_shader_preview(int in_line);
	void _remove_shader_preview(int in_line);
	void _clear_previews();
	void _redraw_preview_lines();
	void _recompile_previews();
	void _update_parameters();
	void _update_steps_panel();
	void _show_steps_code();
	void _apply_steps_code(const String &in_code);

	TextShaderPreviewLineLayer *_get_preview_line_layer() const;
	TextShaderPreview *_get_preview(int in_line) const;

protected:
	class EditMenusShTE : public EditMenusCEB {
		ORBLIT_CLASS(EditMenusShTE, EditMenusCEB);

	protected:
		void _update_breakpoint_list() override;

	public:
		virtual bool handles(ScriptEditorBase *in_seb) override { return Object::cast_to<ShaderTextEditor>(in_seb); }

		EditMenusShTE(DocumentEditorContainer *in_document_editor_container) : EditMenusCEB(in_document_editor_container, "Shader Previews") {}
	};

	void _notification(int in_what);

	virtual void _validate_script() override;

	virtual void _load_theme_settings() override;

	virtual void _code_complete_script(const String &in_code_arg, List<EditorLanguage::CompletionOption> *out_options, bool &out_force) override;

	virtual void _breakpoint_toggled(int in_row_arg) override;
	void _update_shader_previews();

public:
	virtual String get_doc_url_path() override { return "/tutorials/shaders/shader_reference/index.html"; }

	virtual bool show_members_overview() override { return false; }

	virtual void set_edited_resource(const Ref<Resource> &in_res) override;

	virtual void goto_line_centered(int in_line, int in_column = 0) override;

	void set_code_block_changed(const String &in_code_arg);
	virtual void apply_code() override;

	virtual EditMenusBase *create_edit_menu(DocumentEditorContainer *in_document_editor_container) override { return heap_new(EditMenusShTE(in_document_editor_container)); }

	static void register_editor();

	ShaderTextEditor();
};

/**************************************************************************/
/*  shader_text_editor.h                                                  */

#pragma once

#include "editor/script/script_editor_base.h"
#include "systems/rendering/shader_warnings.h"

class PanelContainer;
class ScrollContainer;
class ShaderLanguage;
class TextShaderPreview;
class TextShaderPreviewLineLayer;
class Timer;
struct ShaderBuildError;

class ShaderTextEditor : public CodeEditorBase {
	ORBLIT_CLASS(ShaderTextEditor, CodeEditorBase);

	static ScriptEditorBase *create_editor(const Ref<Resource> &resource);

	// Previews are keyed by line. The breakpoint gutter turns them on and off.
	HashMap<int, TextShaderPreview *> previews;
	TextShaderPreviewLineLayer *preview_line_layer = nullptr;
	PanelContainer *preview_panel = nullptr;
	VBoxContainer *preview_box = nullptr;
	VBoxContainer *preview_vbox = nullptr;
	Timer *preview_timer = nullptr;
	ScrollContainer *preview_sbox = nullptr;
	Button *update_params_btn = nullptr;
	Button *remove_all_btn = nullptr;
	bool pending_update_shader_previews = false;

	Error last_compile_result = Error::OK;
	List<ShaderWarning> warnings;
	Color marked_line_color = Color(1, 1, 1);
	bool dependencies_changed = true;
	bool block_shader_changed = false;
	String previous_name;

	void _build_preview_column();
	void _build_preview_stack();
	void _build_preview_toolbar();
	void _update_theme();

	void _check_shader_mode();
	void _shader_changed();
	virtual bool _edit_option(int option) override;

	void _compile(const String &code);
	void _show_build_error(const ShaderBuildError &error);
	void _report_warnings(ShaderLanguage &language);
	void _update_warning_panel();
	void _add_warning_row(const ShaderWarning &warning);
	void _update_warnings(bool validate);

	void _add_shader_preview(int line);
	void _remove_shader_preview(int line);
	void _redraw_preview_lines();
	void _recompile_previews();
	void _update_parameters();

protected:
	class EditMenusShTE : public EditMenusCEB {
		ORBLIT_CLASS(EditMenusShTE, EditMenusCEB);

	protected:
		void _update_breakpoint_list() override;

	public:
		virtual bool handles(ScriptEditorBase *editor) override { return Object::cast_to<ShaderTextEditor>(editor); }

		EditMenusShTE(DocumentEditorContainer *container) : EditMenusCEB(container, "Shader Previews") {}
	};

	void _notification(int what);

	virtual void _validate_script() override;
	virtual void _load_theme_settings() override;
	virtual void _code_complete_script(const String &code, List<EditorLanguage::CompletionOption> *out_options, bool &out_force) override;
	virtual void _breakpoint_toggled(int line) override;
	void _update_shader_previews();

public:
	virtual String get_doc_url_path() override { return "/tutorials/shaders/shader_reference/index.html"; }
	virtual bool show_members_overview() override { return false; }
	virtual void set_edited_resource(const Ref<Resource> &resource) override;
	virtual void goto_line_centered(int line, int column = 0) override;

	void set_code_block_changed(const String &code);
	virtual void apply_code() override;

	virtual EditMenusBase *create_edit_menu(DocumentEditorContainer *container) override { return heap_new(EditMenusShTE(container)); }

	static void register_editor();

	ShaderTextEditor();
};

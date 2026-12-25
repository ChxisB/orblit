/**************************************************************************/
/*  shader_steps_panel.h                                                  */

#pragma once

#include "scene/resources/shader.h"
#include "scene/ui/panel_container.h"

class Label;
class MaterialEditor;
class MenuButton;
class ShaderMaterial;
class VBoxContainer;

// Settings, steps and a preview beside the shader code. It never edits the code
// itself: each button emits code_edited with the whole new text.
class EditorShaderStepsPanel final : public PanelContainer {
	ORBLIT_CLASS(EditorShaderStepsPanel, PanelContainer);

	String code;
	Shader::Mode mode = Shader::MODE_SPATIAL;
	int step_count = 0;
	bool compiles = true;

	VBoxContainer *settings_box = nullptr;
	VBoxContainer *steps_box = nullptr;
	MenuButton *add_button = nullptr;
	Control *preview_frame = nullptr;
	MaterialEditor *preview = nullptr;
	Ref<ShaderMaterial> preview_material;
	Label *status = nullptr;

	void _rebuild();
	void _rebuild_settings();
	void _add_step_row(const String &in_name, int in_line, bool in_enabled, int in_index);
	void _add_pressed(int in_kind);
	void _step_toggled(bool in_on, int in_index);
	void _move_pressed(int in_index, int in_by);
	void _remove_pressed(int in_index);
	void _line_pressed(int in_line);
	void _update_status();

protected:
	static void register_members();
	void _notification(int in_what);

public:
	void show_code(const String &in_code, Shader::Mode in_mode, bool in_compiles);
	void show_preview(const Ref<Shader> &in_shader);
	void add_step(const String &in_id);

	int get_step_count() const { return step_count; }
	String get_status_text() const;

	EditorShaderStepsPanel();
};

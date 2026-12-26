/**************************************************************************/
/*  shader_steps_panel.h                                                  */

#pragma once

#include "scene/resources/shader.h"
#include "scene/ui/panel_container.h"

class Button;
class CheckBox;
class HBoxContainer;
class Label;
class MaterialEditor;
class MenuButton;
class ShaderMaterial;
class VBoxContainer;

// Settings, steps and a preview beside the shader code. It never edits the code
// itself: each button emits code_edited with the whole new text.
class EditorShaderStepsPanel final : public PanelContainer {
	ORBLIT_CLASS(EditorShaderStepsPanel, PanelContainer);

	// Rows are kept and written over, so keyboard focus stays where it was.
	struct StepRow {
		HBoxContainer *box = nullptr;
		CheckBox *on = nullptr;
		Button *name = nullptr;
		Button *up = nullptr;
		Button *down = nullptr;
		Button *remove = nullptr;
	};

	String code;
	Shader::Mode mode = Shader::MODE_SPATIAL;
	bool compiles = true;

	Vector<StepRow> step_rows;
	Vector<Button *> setting_buttons;
	VBoxContainer *settings_box = nullptr;
	Label *settings_heading = nullptr;
	VBoxContainer *steps_box = nullptr;
	Label *no_steps = nullptr;
	MenuButton *add_button = nullptr;
	Control *preview_frame = nullptr;
	MaterialEditor *preview = nullptr;
	Ref<ShaderMaterial> preview_material;
	Label *status = nullptr;

	void _show_steps();
	void _show_settings();
	void _add_step_row();
	void _show_step_row(const StepRow &in_row, const String &in_name, bool in_enabled, bool in_is_last);
	void _add_pressed(int in_kind);
	void _step_toggled(bool in_on, int in_index);
	void _move_pressed(int in_index, int in_by);
	void _remove_pressed(int in_index);
	void _step_pressed(int in_index);
	void _setting_pressed(int in_index);
	void _update_status();

protected:
	static void register_members();
	void _notification(int in_what);

public:
	void show_code(const String &in_code, Shader::Mode in_mode, bool in_compiles);
	void show_preview(const Ref<Shader> &in_shader);
	void add_step(const String &in_id);

	int get_step_count() const { return step_rows.size(); }
	String get_status_text() const;

	EditorShaderStepsPanel();
};

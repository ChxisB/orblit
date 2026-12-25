/**************************************************************************/
/*  shader_steps_panel.cpp                                                */

#include "shader_steps_panel.h"

#include "core/object/callable_mp.h"
#include "editor/editor_string_names.h"
#include "editor/scene/material_editor_plugin.h"
#include "editor/shader/shader_steps.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/material.h"
#include "scene/ui/box_container.h"
#include "scene/ui/check_box.h"
#include "scene/ui/label.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/scroll_container.h"

static Button *_shader_step_button(Control *in_row, const String &in_tooltip) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation("FlatButton");
	button->set_tooltip_text(in_tooltip);
	button->set_accessibility_name(in_tooltip);
	in_row->add_child(button);
	return button;
}

static Label *_shader_step_note(Control *in_parent, const String &in_text) {
	Label *label = heap_new(Label);
	label->set_theme_type_variation("DockNote");
	label->set_text(in_text);
	label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	in_parent->add_child(label);
	return label;
}

static void _shader_step_drop(Control *in_parent, Control *in_child) {
	in_parent->remove_child(in_child);
	in_child->queue_destroy();
}

void EditorShaderStepsPanel::show_code(const String &in_code, Shader::Mode in_mode, bool in_compiles) {
	code = in_code;
	mode = in_mode;
	compiles = in_compiles;
	_show_settings();
	_show_steps();
	_update_status();
}

void EditorShaderStepsPanel::show_preview(const Ref<Shader> &in_shader) {
	if (!preview) {
		preview = heap_new(MaterialEditor);
		preview->set_autohide_buttons(true);
		// The material view asks for more height than this corner has.
		preview->set_custom_minimum_size(Size2());
		preview->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
		preview_frame->add_child(preview);
		preview_material.instantiate();
	}
	preview_material->set_shader(in_shader);
	preview->edit(preview_material, Ref<Environment>());
}

void EditorShaderStepsPanel::add_step(const String &in_id) {
	emit_signal(CACHED_NAME("code_edited"), ShaderSteps::with_step(code, in_id, mode));
}

String EditorShaderStepsPanel::get_status_text() const {
	return status->get_text();
}

void EditorShaderStepsPanel::_show_steps() {
	const Vector<ShaderSteps::Step> steps = ShaderSteps::read(code);
	while (step_rows.size() < steps.size()) {
		_add_step_row();
	}
	while (step_rows.size() > steps.size()) {
		_shader_step_drop(steps_box, step_rows[step_rows.size() - 1].box);
		step_rows.remove_at(step_rows.size() - 1);
	}
	for (int i = 0; i < steps.size(); i++) {
		_show_step_row(step_rows[i], steps[i].name, steps[i].enabled, i == steps.size() - 1);
		step_rows[i].up->set_disabled(i == 0);
	}
	no_steps->set_visible(steps.is_empty());
}

void EditorShaderStepsPanel::_show_settings() {
	const Vector<ShaderSteps::Setting> settings = ShaderSteps::read_settings(code);
	while (setting_buttons.size() < settings.size()) {
		Button *button = _shader_step_button(settings_box, TTR("Show this setting in the code."));
		button->set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
		button->connect(SCENE_NAME(pressed), member_callable(this, &EditorShaderStepsPanel::_setting_pressed).bind(setting_buttons.size()));
		setting_buttons.push_back(button);
	}
	while (setting_buttons.size() > settings.size()) {
		_shader_step_drop(settings_box, setting_buttons[setting_buttons.size() - 1]);
		setting_buttons.remove_at(setting_buttons.size() - 1);
	}
	for (int i = 0; i < settings.size(); i++) {
		setting_buttons[i]->set_text(settings[i].name);
		setting_buttons[i]->set_accessibility_name(settings[i].name);
	}
	settings_heading->set_visible(!settings.is_empty());
}

void EditorShaderStepsPanel::_add_step_row() {
	const int index = step_rows.size();
	StepRow row;
	row.box = heap_new(HBoxContainer);
	steps_box->add_child(row.box);

	row.on = heap_new(CheckBox);
	row.on->set_tooltip_text(TTR("Turn this step on or off."));
	row.on->connect(SCENE_NAME(toggled), member_callable(this, &EditorShaderStepsPanel::_step_toggled).bind(index));
	row.box->add_child(row.on);

	row.name = _shader_step_button(row.box, TTR("Show this step in the code."));
	row.name->set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
	row.name->set_h_size_flags(SIZE_EXPAND_FILL);
	row.name->connect(SCENE_NAME(pressed), member_callable(this, &EditorShaderStepsPanel::_step_pressed).bind(index));

	row.up = _shader_step_button(row.box, TTR("Move up"));
	row.up->connect(SCENE_NAME(pressed), member_callable(this, &EditorShaderStepsPanel::_move_pressed).bind(index, -1));
	row.down = _shader_step_button(row.box, TTR("Move down"));
	row.down->connect(SCENE_NAME(pressed), member_callable(this, &EditorShaderStepsPanel::_move_pressed).bind(index, 1));
	row.remove = _shader_step_button(row.box, TTR("Remove this step"));
	row.remove->connect(SCENE_NAME(pressed), member_callable(this, &EditorShaderStepsPanel::_remove_pressed).bind(index));
	step_rows.push_back(row);
}

void EditorShaderStepsPanel::_show_step_row(const StepRow &in_row, const String &in_name, bool in_enabled, bool in_is_last) {
	in_row.on->set_pressed_no_signal(in_enabled);
	in_row.on->set_accessibility_name(in_name);
	in_row.name->set_text(TTR(in_name));
	in_row.name->set_accessibility_name(TTR(in_name));
	in_row.down->set_disabled(in_is_last);
	in_row.up->set_button_icon(get_editor_theme_icon(CACHED_NAME("MoveUp")));
	in_row.down->set_button_icon(get_editor_theme_icon(CACHED_NAME("MoveDown")));
	in_row.remove->set_button_icon(get_editor_theme_icon(CACHED_NAME("Remove")));
}

void EditorShaderStepsPanel::_add_pressed(int in_kind) {
	add_step(ShaderSteps::KINDS[in_kind].id);
}

void EditorShaderStepsPanel::_step_toggled(bool in_on, int in_index) {
	emit_signal(CACHED_NAME("code_edited"), ShaderSteps::with_enabled(code, in_index, in_on));
}

void EditorShaderStepsPanel::_move_pressed(int in_index, int in_by) {
	const StepRow &row = step_rows[in_index];
	const bool had_focus = (in_by < 0 ? row.up : row.down)->has_focus();
	emit_signal(CACHED_NAME("code_edited"), ShaderSteps::with_moved(code, in_index, in_by));
	const int to = in_index + in_by;
	if (had_focus && to >= 0 && to < step_rows.size()) {
		(in_by < 0 ? step_rows[to].up : step_rows[to].down)->grab_focus();
	}
}

void EditorShaderStepsPanel::_remove_pressed(int in_index) {
	const bool had_focus = step_rows[in_index].remove->has_focus();
	emit_signal(CACHED_NAME("code_edited"), ShaderSteps::without(code, in_index));
	if (!had_focus) {
		return;
	}
	Button *next = step_rows.is_empty() ? add_button : step_rows[MIN(in_index, step_rows.size() - 1)].remove;
	next->grab_focus();
}

void EditorShaderStepsPanel::_step_pressed(int in_index) {
	const Vector<ShaderSteps::Step> steps = ShaderSteps::read(code);
	if (in_index < steps.size()) {
		emit_signal(CACHED_NAME("line_requested"), steps[in_index].first_line);
	}
}

void EditorShaderStepsPanel::_setting_pressed(int in_index) {
	const Vector<ShaderSteps::Setting> settings = ShaderSteps::read_settings(code);
	if (in_index < settings.size()) {
		emit_signal(CACHED_NAME("line_requested"), settings[in_index].line);
	}
}

void EditorShaderStepsPanel::_update_status() {
	status->set_text(compiles ? TTR("No problems") : TTR("There is a problem. See the marked line."));
	status->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(compiles ? CACHED_NAME("success_color") : CACHED_NAME("error_color"), EditorStringName(Editor)));
}

void EditorShaderStepsPanel::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		_show_steps();
		_update_status();
	}
}

void EditorShaderStepsPanel::register_members() {
	ADD_SIGNAL(MethodInfo("code_edited", PropertyInfo(Variant::STRING, "code")));
	ADD_SIGNAL(MethodInfo("line_requested", PropertyInfo(Variant::INT, "line")));
}

EditorShaderStepsPanel::EditorShaderStepsPanel() {
	set_theme_type_variation("DockCard");
	set_custom_minimum_size(Size2(220, 0) * EDSCALE);

	VBoxContainer *column = heap_new(VBoxContainer);
	add_child(column);

	ScrollContainer *scroll = heap_new(ScrollContainer);
	scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	scroll->set_v_size_flags(SIZE_EXPAND_FILL);
	// The steps are the point of the panel, so a short one still shows some.
	scroll->set_custom_minimum_size(Size2(0, 96) * EDSCALE);
	column->add_child(scroll);

	VBoxContainer *lists = heap_new(VBoxContainer);
	lists->set_h_size_flags(SIZE_EXPAND_FILL);
	scroll->add_child(lists);

	_shader_step_note(lists, TTR("Steps, run from top to bottom"));
	steps_box = heap_new(VBoxContainer);
	lists->add_child(steps_box);
	no_steps = _shader_step_note(lists, TTR("No steps yet. Press Add step to see one work."));
	settings_heading = _shader_step_note(lists, TTR("Settings"));
	settings_box = heap_new(VBoxContainer);
	lists->add_child(settings_box);

	HBoxContainer *result = heap_new(HBoxContainer);
	column->add_child(result);
	preview_frame = heap_new(Control);
	preview_frame->set_custom_minimum_size(Size2(72, 72) * EDSCALE);
	result->add_child(preview_frame);

	VBoxContainer *actions = heap_new(VBoxContainer);
	actions->set_h_size_flags(SIZE_EXPAND_FILL);
	result->add_child(actions);
	add_button = heap_new(MenuButton);
	add_button->set_flat(false);
	add_button->set_theme_type_variation("DockPrimaryButton");
	add_button->set_text(TTRC("Add step"));
	for (const ShaderSteps::Kind &kind : ShaderSteps::KINDS) {
		add_button->get_popup()->add_item(TTR(kind.name), add_button->get_popup()->get_item_count());
	}
	add_button->get_popup()->connect(CACHED_NAME("id_pressed"), member_callable(this, &EditorShaderStepsPanel::_add_pressed));
	actions->add_child(add_button);
	status = _shader_step_note(actions, String());
}

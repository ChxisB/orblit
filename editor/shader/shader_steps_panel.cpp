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

static void _shader_step_clear(Control *in_parent) {
	while (in_parent->get_child_count() > 0) {
		Entity *child = in_parent->get_child(0);
		in_parent->remove_child(child);
		child->queue_destroy();
	}
}

void EditorShaderStepsPanel::show_code(const String &in_code, Shader::Mode in_mode, bool in_compiles) {
	code = in_code;
	mode = in_mode;
	compiles = in_compiles;
	_rebuild();
	_update_status();
}

void EditorShaderStepsPanel::show_preview(const Ref<Shader> &in_shader) {
	if (!preview) {
		preview = heap_new(MaterialEditor);
		preview->set_autohide_buttons(true);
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

void EditorShaderStepsPanel::_rebuild() {
	_rebuild_settings();

	_shader_step_clear(steps_box);
	const Vector<ShaderSteps::Step> steps = ShaderSteps::read(code);
	step_count = steps.size();
	for (int i = 0; i < step_count; i++) {
		_add_step_row(steps[i].name, steps[i].first_line, steps[i].enabled, i);
	}
	if (step_count == 0) {
		_shader_step_note(steps_box, TTR("No steps yet. Press Add step to see one work."));
	}
}

void EditorShaderStepsPanel::_rebuild_settings() {
	_shader_step_clear(settings_box);
	const Vector<ShaderSteps::Setting> settings = ShaderSteps::read_settings(code);
	for (const ShaderSteps::Setting &setting : settings) {
		Button *button = _shader_step_button(settings_box, TTR("Show this setting in the code."));
		button->set_text(setting.name);
		button->set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
		button->connect(SCENE_NAME(pressed), member_callable(this, &EditorShaderStepsPanel::_line_pressed).bind(setting.line));
	}
	if (settings.is_empty()) {
		_shader_step_note(settings_box, TTR("None yet. A uniform line adds one."));
	}
}

void EditorShaderStepsPanel::_add_step_row(const String &in_name, int in_line, bool in_enabled, int in_index) {
	HBoxContainer *row = heap_new(HBoxContainer);
	steps_box->add_child(row);

	CheckBox *on = heap_new(CheckBox);
	on->set_pressed_no_signal(in_enabled);
	on->set_tooltip_text(TTR("Turn this step on or off."));
	on->set_accessibility_name(in_name);
	on->connect(SCENE_NAME(toggled), member_callable(this, &EditorShaderStepsPanel::_step_toggled).bind(in_index));
	row->add_child(on);

	Button *name = _shader_step_button(row, TTR("Show this step in the code."));
	name->set_text(TTR(in_name));
	name->set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
	name->set_h_size_flags(SIZE_EXPAND_FILL);
	name->connect(SCENE_NAME(pressed), member_callable(this, &EditorShaderStepsPanel::_line_pressed).bind(in_line));

	Button *up = _shader_step_button(row, TTR("Move up"));
	up->set_button_icon(get_editor_theme_icon(CACHED_NAME("MoveUp")));
	up->set_disabled(in_index == 0);
	up->connect(SCENE_NAME(pressed), member_callable(this, &EditorShaderStepsPanel::_move_pressed).bind(in_index, -1));

	Button *down = _shader_step_button(row, TTR("Move down"));
	down->set_button_icon(get_editor_theme_icon(CACHED_NAME("MoveDown")));
	down->set_disabled(in_index == step_count - 1);
	down->connect(SCENE_NAME(pressed), member_callable(this, &EditorShaderStepsPanel::_move_pressed).bind(in_index, 1));

	Button *remove = _shader_step_button(row, TTR("Remove this step"));
	remove->set_button_icon(get_editor_theme_icon(CACHED_NAME("Remove")));
	remove->connect(SCENE_NAME(pressed), member_callable(this, &EditorShaderStepsPanel::_remove_pressed).bind(in_index));
}

void EditorShaderStepsPanel::_add_pressed(int in_kind) {
	add_step(ShaderSteps::KINDS[in_kind].id);
}

void EditorShaderStepsPanel::_step_toggled(bool in_on, int in_index) {
	emit_signal(CACHED_NAME("code_edited"), ShaderSteps::with_enabled(code, in_index, in_on));
}

void EditorShaderStepsPanel::_move_pressed(int in_index, int in_by) {
	emit_signal(CACHED_NAME("code_edited"), ShaderSteps::with_moved(code, in_index, in_by));
}

void EditorShaderStepsPanel::_remove_pressed(int in_index) {
	emit_signal(CACHED_NAME("code_edited"), ShaderSteps::without(code, in_index));
}

void EditorShaderStepsPanel::_line_pressed(int in_line) {
	emit_signal(CACHED_NAME("line_requested"), in_line);
}

void EditorShaderStepsPanel::_update_status() {
	status->set_text(compiles ? TTR("No problems") : TTR("There is a problem. See the marked line."));
	status->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(compiles ? CACHED_NAME("success_color") : CACHED_NAME("error_color"), EditorStringName(Editor)));
}

void EditorShaderStepsPanel::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		_rebuild();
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
	column->add_child(scroll);

	VBoxContainer *lists = heap_new(VBoxContainer);
	lists->set_h_size_flags(SIZE_EXPAND_FILL);
	scroll->add_child(lists);

	_shader_step_note(lists, TTR("Settings"));
	settings_box = heap_new(VBoxContainer);
	lists->add_child(settings_box);
	_shader_step_note(lists, TTR("Steps, run from top to bottom"));
	steps_box = heap_new(VBoxContainer);
	lists->add_child(steps_box);

	add_button = heap_new(MenuButton);
	add_button->set_flat(false);
	add_button->set_theme_type_variation("DockPrimaryButton");
	add_button->set_text(TTRC("Add step"));
	for (const ShaderSteps::Kind &kind : ShaderSteps::KINDS) {
		add_button->get_popup()->add_item(TTR(kind.name), add_button->get_popup()->get_item_count());
	}
	add_button->get_popup()->connect(CACHED_NAME("id_pressed"), member_callable(this, &EditorShaderStepsPanel::_add_pressed));
	column->add_child(add_button);

	HBoxContainer *result = heap_new(HBoxContainer);
	column->add_child(result);
	preview_frame = heap_new(Control);
	preview_frame->set_custom_minimum_size(Size2(96, 96) * EDSCALE);
	result->add_child(preview_frame);
	status = _shader_step_note(result, String());
	status->set_h_size_flags(SIZE_EXPAND_FILL);
}

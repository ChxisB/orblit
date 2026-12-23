/**************************************************************************/
/*  script_text_editor_build.cpp                                          */

#include "core/object/callable_mp.h"
#include "editor/script/script_text_editor.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/style_box_flat.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/split_container.h"

void ScriptTextEditor::_build_connection_gutter() {
	CodeEdit *edit = _edit();
	connection_gutter = 1;
	edit->add_gutter(connection_gutter);
	edit->set_gutter_name(connection_gutter, "connection_gutter");
	edit->set_gutter_draw(connection_gutter, false);
	edit->set_gutter_overwritable(connection_gutter, true);
	edit->set_gutter_type(connection_gutter, TextEdit::GUTTER_TYPE_ICON);
}

void ScriptTextEditor::_build_errors_panel() {
	errors_panel = heap_new(RichTextLabel);
	errors_panel->set_focus_mode(FOCUS_CLICK);
	errors_panel->set_meta_underline(true);
	errors_panel->set_selection_enabled(true);
	errors_panel->set_context_menu_enabled(true);
	errors_panel->set_h_size_flags(SIZE_EXPAND_FILL);
	errors_panel->set_custom_minimum_size(Size2(0, 100 * EDSCALE));
	errors_panel->hide();
}

// The label that explains the keys of a drop. Its colors come from the theme settings later.
void ScriptTextEditor::_build_drag_info_label() {
	drag_info_label = heap_new(Label);
	drag_info_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	drag_info_label->add_theme_constant_override("line_spacing", 0);
	drag_info_label->set_anchors_preset(Control::PRESET_BOTTOM_RIGHT);

	Ref<StyleBoxFlat> box;
	box.instantiate();
	box->set_border_width_all(2 * EDSCALE);
	box->set_corner_radius_all(5 * EDSCALE);
	box->set_corner_detail(5);
	box->set_expand_margin_all(5);
	drag_info_label->add_theme_style_override(CoreStringName(normal), box);

	_edit()->connect(SCENE_NAME(mouse_exited), member_callable(this, &ScriptTextEditor::_on_mouse_exited));
	_edit()->add_child(drag_info_label);
	drag_info_label->hide();
}

// The code edit has a hover signal for symbols. This timer is used instead, because it must also
// fire over text that is no symbol, to show warnings and errors.
void ScriptTextEditor::_build_hover_timer() {
	hover_tooltip_timer = heap_new(Timer);
	hover_tooltip_timer->set_wait_time(0.5);
	hover_tooltip_timer->set_one_shot(true);
	hover_tooltip_timer->connect("timeout", member_callable(this, &ScriptTextEditor::_on_hover_tooltip_timer_timeout));
	add_child(hover_tooltip_timer, false, INTERNAL_MODE_FRONT);
}

void ScriptTextEditor::_enable_code_editor() {
	CodeEdit *edit = _edit();
	edit->connect("gutter_added", member_callable(this, &ScriptTextEditor::_update_gutter_indexes));
	edit->connect("gutter_removed", member_callable(this, &ScriptTextEditor::_update_gutter_indexes));
	edit->connect("gutter_clicked", member_callable(this, &ScriptTextEditor::_gutter_clicked));
	edit->connect("_fold_line_updated", member_callable(this, &ScriptTextEditor::_update_background_color));
	edit->connect("symbol_lookup", member_callable(this, &ScriptTextEditor::_lookup_symbol));
	edit->connect("symbol_validate", member_callable(this, &ScriptTextEditor::_validate_symbol));
	code_editor->connect("show_errors_panel", member_callable(this, &ScriptTextEditor::_show_errors_panel));
	_update_gutter_indexes();

	editor_box->add_child(errors_panel);
	errors_panel->connect("meta_clicked", member_callable(this, &ScriptTextEditor::_error_clicked));

	quick_open = heap_new(ScriptEditorQuickOpen);
	quick_open->set_title(TTRC("Go to Function"));
	quick_open->connect("goto_line", member_callable(this, &ScriptTextEditor::_goto_line));
	add_child(quick_open);

	add_child(connection_info_dialog);
}

ScriptEditorBase *ScriptTextEditor::create_editor(const Ref<Resource> &in_resource) {
	if (!Object::cast_to<Script>(*in_resource)) {
		return nullptr;
	}
	return heap_new(ScriptTextEditor);
}

ScriptTextEditor::ScriptTextEditor() {
	CodeEdit *edit = _edit();
	editor_box->add_child(code_editor);
	editor_box->add_child(warnings_panel);

	edit->set_draw_breakpoints_gutter(true);
	edit->set_draw_executing_lines_gutter(true);
	edit->connect("caret_changed", member_callable(this, &ScriptTextEditor::_on_caret_moved));
	code_editor->connect("navigation_preview_ended", member_callable(this, &ScriptTextEditor::_on_caret_moved));

	_build_connection_gutter();
	_build_errors_panel();
	_build_drag_info_label();
	_build_inline_color_picker();
	connection_info_dialog = heap_new(ConnectionInfoDialog);
	_build_hover_timer();

	update_settings();
	set_shortcut_input_enabled(true);
	SET_DRAG_FORWARDING_GCD(edit, ScriptTextEditor);
}

ScriptTextEditor::~ScriptTextEditor() {
	// Until the editor is enabled these two have no parent to free them.
	if (!editor_enabled) {
		heap_delete(errors_panel);
		heap_delete(connection_info_dialog);
	}
}

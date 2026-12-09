/**************************************************************************/
/*  animation_state_machine_editor_build.cpp                              */

#include "core/object/callable_mp.h"
#include "editor/animation/animation_state_machine_editor.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/separator.h"

Button *AnimationNodeStateMachineEditor::_make_tool_button(HBoxContainer *in_parent, const String &in_tooltip) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_tooltip_text(in_tooltip);
	in_parent->add_child(button);
	return button;
}

void AnimationNodeStateMachineEditor::_build_toolbar(HBoxContainer *in_parent) {
	// The three modes exclude each other.
	Ref<ButtonGroup> modes;
	modes.instantiate();
	const Callable refresh_mode = member_callable(this, &AnimationNodeStateMachineEditor::_update_mode);

	tools.select = _make_tool_button(in_parent, TTR("Select and move nodes.\nRMB: Add node at position clicked.\nShift+LMB+Drag: Connects the selected node with another node or creates a new node if you select an area without nodes."));
	tools.create = _make_tool_button(in_parent, TTR("Create new nodes."));
	tools.connect = _make_tool_button(in_parent, TTR("Connect nodes."));
	for (Button *mode : { tools.select, tools.create, tools.connect }) {
		mode->set_toggle_mode(true);
		mode->set_button_group(modes);
		mode->connect(SCENE_NAME(pressed), refresh_mode, CONNECT_DEFERRED);
	}
	tools.select->set_pressed(true);
	tools.select->set_accessibility_name(TTRC("Select and move nodes."));

	tools.selection_row = heap_new(HBoxContainer);
	in_parent->add_child(tools.selection_row);
	tools.selection_row->add_child(heap_new(VSeparator));
	tools.erase = _make_tool_button(tools.selection_row, TTR("Remove selected node or transition."));
	tools.erase->connect(SCENE_NAME(pressed), member_callable(this, &AnimationNodeStateMachineEditor::_erase_selected));
	tools.erase->set_disabled(true);

	tools.transition_row = heap_new(HBoxContainer);
	in_parent->add_child(tools.transition_row);
	tools.transition_row->add_child(heap_new(VSeparator));
	tools.transition_row->add_child(heap_new(Label(TTR("Transition"))));
	tools.switch_mode = heap_new(OptionButton);
	tools.transition_row->add_child(tools.switch_mode);
	tools.auto_advance = _make_tool_button(tools.transition_row, TTR("New Transitions Should Auto Advance"));
	tools.auto_advance->set_toggle_mode(true);
	tools.auto_advance->set_pressed(true);

	in_parent->add_spacer();
	in_parent->add_child(heap_new(Label(TTR("Play Mode"))));
	tools.play_mode = heap_new(OptionButton);
	in_parent->add_child(tools.play_mode);
}

void AnimationNodeStateMachineEditor::_build_canvas() {
	canvas.panel = heap_new(PanelContainer);
	canvas.panel->set_clip_contents(true);
	canvas.panel->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	add_child(canvas.panel);
	canvas.panel->set_v_size_flags(SIZE_EXPAND_FILL);

	canvas.area = heap_new(Control);
	canvas.panel->add_child(canvas.area);
	canvas.area->connect(SCENE_NAME(gui_input), member_callable(this, &AnimationNodeStateMachineEditor::_on_gui_input));
	canvas.area->connect(SCENE_NAME(draw), member_callable(this, &AnimationNodeStateMachineEditor::_draw_graph));
	canvas.area->set_focus_mode(FOCUS_ALL);
	canvas.area->set_mouse_filter(Control::MOUSE_FILTER_PASS);

	canvas.play_pos = heap_new(Control);
	canvas.area->add_child(canvas.play_pos);
	canvas.play_pos->set_mouse_filter(MOUSE_FILTER_PASS); // The progress lines never take input.
	canvas.play_pos->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	canvas.play_pos->connect(SCENE_NAME(draw), member_callable(this, &AnimationNodeStateMachineEditor::_draw_progress_all));

	const Callable scrolled = member_callable(this, &AnimationNodeStateMachineEditor::_scroll_changed);
	canvas.v_bar = heap_new(VScrollBar);
	canvas.area->add_child(canvas.v_bar);
	canvas.v_bar->set_anchors_and_offsets_preset(PRESET_RIGHT_WIDE);
	canvas.v_bar->connect(SCENE_NAME(value_changed), scrolled);

	canvas.h_bar = heap_new(HScrollBar);
	canvas.area->add_child(canvas.h_bar);
	canvas.h_bar->set_anchors_and_offsets_preset(PRESET_BOTTOM_WIDE);
	canvas.h_bar->set_offset(SIDE_RIGHT, -canvas.v_bar->get_size().x * EDSCALE);
	canvas.h_bar->connect(SCENE_NAME(value_changed), scrolled);
}

void AnimationNodeStateMachineEditor::_build_menus() {
	const Callable stop_linking = member_callable(this, &AnimationNodeStateMachineEditor::_stop_connecting);
	const Callable connect_to = member_callable(this, &AnimationNodeStateMachineEditor::_connect_to);

	popups.add = heap_new(PopupMenu);
	add_child(popups.add);
	popups.add->connect(SCENE_NAME(id_pressed), member_callable(this, &AnimationNodeStateMachineEditor::_add_menu_type));
	popups.add->connect("popup_hide", stop_linking);

	popups.animations = heap_new(PopupMenu);
	popups.animations->set_search_bar_enabled(true);
	popups.animations->set_search_bar_min_item_count(10);
	popups.animations->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	popups.add->add_child(popups.animations);
	popups.animations->connect("index_pressed", member_callable(this, &AnimationNodeStateMachineEditor::_add_animation_type));

	popups.connect = heap_new(PopupMenu);
	add_child(popups.connect);
	popups.connect->connect(SCENE_NAME(id_pressed), connect_to);
	popups.connect->connect("popup_hide", stop_linking);

	popups.machines = heap_new(PopupMenu);
	popups.machines->set_name("state_machines");
	popups.machines->connect(SCENE_NAME(id_pressed), connect_to);
	popups.connect->add_child(popups.machines);

	popups.ends = heap_new(PopupMenu);
	popups.ends->set_name("end_nodes");
	popups.ends->connect(SCENE_NAME(id_pressed), connect_to);
	popups.connect->add_child(popups.ends);
}

void AnimationNodeStateMachineEditor::_build_dialogs() {
	popups.rename = heap_new(Popup);
	add_child(popups.rename);
	popups.rename_field = heap_new(LineEdit);
	popups.rename->add_child(popups.rename_field);
	popups.rename_field->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	popups.rename_field->connect(SCENE_NAME(text_submitted), member_callable(this, &AnimationNodeStateMachineEditor::_name_edited));
	popups.rename_field->connect(SCENE_NAME(focus_exited), member_callable(this, &AnimationNodeStateMachineEditor::_name_edited_focus_out));

	popups.open_file = heap_new(EditorFileDialog);
	add_child(popups.open_file);
	popups.open_file->set_title(TTR("Open Animation Node"));
	popups.open_file->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
	popups.open_file->connect("file_selected", member_callable(this, &AnimationNodeStateMachineEditor::_file_opened));
}

AnimationNodeStateMachineEditor::AnimationNodeStateMachineEditor() {
	singleton = this;

	HBoxContainer *top_row = heap_new(HBoxContainer);
	add_child(top_row);
	_build_toolbar(top_row);

	_build_canvas();
	set_custom_minimum_size(Size2(0, 300 * EDSCALE));

	_build_menus();
	_build_dialogs();
}

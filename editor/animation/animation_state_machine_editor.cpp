/**************************************************************************/
/*  animation_state_machine_editor.cpp                                    */

#include "animation_state_machine_editor.h"

#include "editor/editor_node.h"
#include "scene/stage/viewport.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel_container.h"

AnimationNodeStateMachineEditor *AnimationNodeStateMachineEditor::singleton = nullptr;

bool AnimationNodeStateMachineEditor::can_edit(const Ref<AnimationNode> &in_node_arg) {
	Ref<AnimationNodeStateMachine> machine = in_node_arg;
	return machine.is_valid();
}

void AnimationNodeStateMachineEditor::edit(const Ref<AnimationNode> &in_node_arg) {
	state_machine = in_node_arg;
	read_only = state_machine.is_valid() && EditorNode::get_singleton()->is_resource_read_only(state_machine);

	if (state_machine.is_valid()) {
		selection.drop_all();
		_update_mode();
		_refresh_canvas();
	}

	tools.create->set_disabled(read_only);
	tools.connect->set_disabled(read_only);
}

Control::CursorShape AnimationNodeStateMachineEditor::get_cursor_shape(const Point2 &in_pos_arg) const {
	if (read_only) {
		return get_default_cursor_shape();
	}

	// Titles are editable, so the text cursor tells the user they can be clicked.
	const Transform2D to_canvas = canvas.panel->get_transform() * canvas.area->get_transform();
	const Point2 local = to_canvas.xform_inv(in_pos_arg);
	const int hit = StateMachineRules::topmost_node(node_rects, local);
	const bool over_title = hit >= 0 && node_rects[hit].name.has_point(local) && state_machine->can_edit_node(node_rects[hit].node_name);
	return over_title ? Control::CURSOR_IBEAM : get_default_cursor_shape();
}

String AnimationNodeStateMachineEditor::get_tooltip(const Point2 &in_pos_arg) const {
	if (hover.name == StringName()) {
		return AnimationTreeNodeEditorPlugin::get_tooltip(in_pos_arg);
	}
	return StateMachineRules::node_tooltip(hover.name, hover.area);
}

void AnimationNodeStateMachineEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme_to_widgets();
		} break;

		case NOTIFICATION_FRAME: {
			_watch_playback();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			hover = NodeHover();
			set_frame_enabled(is_visible_in_stage());
		} break;
	}
}

void AnimationNodeStateMachineEditor::_update_mode() {
	const bool selecting = tools.select->is_pressed();
	tools.selection_row->set_visible(selecting);
	if (selecting) {
		const bool only_boundary = selection.nodes.size() == 1 && (*selection.nodes.begin() == SCENE_NAME(Start) || *selection.nodes.begin() == SCENE_NAME(End));
		tools.erase->set_disabled(selection.picks_nothing() || only_boundary || read_only);
	}

	if (read_only) {
		tools.create->set_pressed(false);
		tools.connect->set_pressed(false);
	}

	tools.transition_row->set_visible(tools.connect->is_pressed());
}

void AnimationNodeStateMachineEditor::_update_connected_nodes(const StringName &in_node_arg) {
	selection.connected.clear();
	if (in_node_arg == StringName()) {
		return;
	}

	selection.connected.insert(in_node_arg);
	for (const StringName &source : state_machine->get_nodes_with_transitions_to(in_node_arg)) {
		selection.connected.insert(source);
	}
	for (const StringName &target : state_machine->get_nodes_with_transitions_from(in_node_arg)) {
		selection.connected.insert(target);
	}
}

void AnimationNodeStateMachineEditor::_refresh_canvas() {
	if (updating) {
		return;
	}
	updating = true;
	canvas.area->queue_redraw();
	updating = false;
}

void AnimationNodeStateMachineEditor::_scroll_changed(double) {
	if (updating) {
		return;
	}
	state_machine->set_graph_offset(Vector2(canvas.h_bar->get_value(), canvas.v_bar->get_value()));
	canvas.area->queue_redraw();
}

void AnimationNodeStateMachineEditor::_open_editor(const String &in_name_arg) {
	AnimationTreeEditor::get_singleton()->enter_editor(in_name_arg);
}

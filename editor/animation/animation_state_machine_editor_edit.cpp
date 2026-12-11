/**************************************************************************/
/*  animation_state_machine_editor_edit.cpp                               */

#include "editor/animation/animation_state_machine_editor.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/option_button.h"

EditorUndoRedoManager *AnimationNodeStateMachineEditor::_start_action(const String &in_name) {
	updating = true;
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(in_name);
	return undo_redo;
}

void AnimationNodeStateMachineEditor::_queue_refresh(EditorUndoRedoManager *in_undo_redo) {
	in_undo_redo->add_do_method(this, "_update_graph");
	in_undo_redo->add_undo_method(this, "_update_graph");
}

void AnimationNodeStateMachineEditor::_warn_about_link(StateMachineRules::LinkVerdict in_verdict) {
	switch (in_verdict) {
		case StateMachineRules::LinkVerdict::SELF:
			EditorNode::get_singleton()->show_warning(TTR("Cannot transition to self!"));
			break;
		case StateMachineRules::LinkVerdict::TO_START:
			EditorNode::get_singleton()->show_warning(TTR("Cannot transition to \"Start\"!"));
			break;
		case StateMachineRules::LinkVerdict::FROM_END:
			EditorNode::get_singleton()->show_warning(TTR("Cannot transition from \"End\"!"));
			break;
		default:
			break;
	}
}

void AnimationNodeStateMachineEditor::_push_transition(int in_index) {
	if (in_index < 0) {
		return;
	}
	EditorNode *editor_node = EditorNode::get_singleton();
	editor_node->push_item(state_machine->get_transition(in_index).ptr(), "", true);
	// A transition across groups is shown with the multi edit, which needs the inspector cleared.
	if (state_machine->is_transition_across_group(in_index)) {
		editor_node->push_item(nullptr, "", true);
	}
}

void AnimationNodeStateMachineEditor::_choose_transition(const StringName &in_from, const StringName &in_to) {
	selection.transition_from = in_from;
	selection.transition_to = in_to;
	selection.transition_index = state_machine->find_transition(in_from, in_to);

	selection.node = StringName();
	selection.nodes.clear();
	selection.connected.clear();
	selection.connected.insert(in_from);
	selection.connected.insert(in_to);

	_push_transition(selection.transition_index);
	_update_mode();
}

void AnimationNodeStateMachineEditor::_add_transition(bool in_nested_action) {
	if (link.from != StringName() && link.to_node != StringName()) {
		_create_transition(in_nested_action);
	}
	link.active = false;
}

void AnimationNodeStateMachineEditor::_create_transition(bool in_nested_action) {
	const Link wanted{ link.from, link.to_node };
	const StateMachineRules::LinkVerdict verdict = StateMachineRules::judge_new_link(wanted, state_machine->has_transition(wanted.from, wanted.to));
	if (verdict == StateMachineRules::LinkVerdict::EXISTS) {
		EditorNode::get_singleton()->show_warning(TTR("Transition already exists!"));
		return;
	}
	if (verdict != StateMachineRules::LinkVerdict::VALID) {
		_warn_about_link(verdict);
		return;
	}

	Ref<AnimationNodeStateMachineTransition> transition;
	transition.instantiate();
	transition->set_advance_mode(tools.auto_advance->is_pressed() ? AnimationNodeStateMachineTransition::AdvanceMode::ADVANCE_MODE_AUTO : AnimationNodeStateMachineTransition::AdvanceMode::ADVANCE_MODE_ENABLED);
	transition->set_switch_mode(AnimationNodeStateMachineTransition::SwitchMode(tools.switch_mode->get_selected()));

	// Inside a larger action the caller owns the commit.
	EditorUndoRedoManager *undo_redo = in_nested_action ? EditorUndoRedoManager::get_singleton() : _start_action(TTR("Add Transition"));
	undo_redo->add_do_method(state_machine.ptr(), "add_transition", wanted.from, wanted.to, transition);
	undo_redo->add_undo_method(state_machine.ptr(), "remove_transition", wanted.from, wanted.to);
	_queue_refresh(undo_redo);
	if (!in_nested_action) {
		undo_redo->commit_action();
		updating = false;
	}

	_choose_transition(wanted.from, wanted.to);
	_push_transition(selection.transition_index);
	_update_mode();
}

void AnimationNodeStateMachineEditor::_reconnect_transition() {
	if (relink.index < 0 || relink.target.is_empty()) {
		return;
	}

	const Link old_link{ state_machine->get_transition_from(relink.index), state_machine->get_transition_to(relink.index) };
	const Link new_link = StateMachineRules::relinked(old_link, relink.target, relink.moves_start);
	// The same transition resource moves, so its settings survive.
	Ref<AnimationNodeStateMachineTransition> transition = state_machine->get_transition(relink.index);

	EditorUndoRedoManager *undo_redo = _start_action(TTR("Reconnect Transition"));
	undo_redo->add_do_method(state_machine.ptr(), "remove_transition", old_link.from, old_link.to);
	undo_redo->add_undo_method(state_machine.ptr(), "add_transition", old_link.from, old_link.to, transition);
	undo_redo->add_do_method(state_machine.ptr(), "add_transition", new_link.from, new_link.to, transition);
	undo_redo->add_undo_method(state_machine.ptr(), "remove_transition", new_link.from, new_link.to);
	undo_redo->add_do_method(this, "_select_transition", new_link.from, new_link.to);
	undo_redo->add_undo_method(this, "_select_transition", old_link.from, old_link.to);
	_queue_refresh(undo_redo);
	undo_redo->commit_action();
	updating = false;

	selection.transition_from = new_link.from;
	selection.transition_to = new_link.to;
	_update_mode();
}

void AnimationNodeStateMachineEditor::_commit_node_move() {
	EditorUndoRedoManager *undo_redo = _start_action(TTR("Move Node"));

	for (const NodeRect &rect : node_rects) {
		if (!selection.nodes.has(rect.node_name)) {
			continue;
		}
		const Vector2 before = state_machine->get_node_position(rect.node_name);
		undo_redo->add_do_method(state_machine.ptr(), "set_node_position", rect.node_name, before + drag.offset / EDSCALE);
		undo_redo->add_undo_method(state_machine.ptr(), "set_node_position", rect.node_name, before);
	}

	_queue_refresh(undo_redo);
	undo_redo->commit_action();
	updating = false;
}

void AnimationNodeStateMachineEditor::_erase_selected() {
	if (!selection.nodes.is_empty()) {
		_erase_nodes();
	}
	if (selection.has_transition_pair() && state_machine->has_transition(selection.transition_from, selection.transition_to)) {
		_erase_transition();
	}

	_update_mode();
	canvas.area->queue_redraw();
}

void AnimationNodeStateMachineEditor::_erase_nodes() {
	EditorUndoRedoManager *undo_redo = _start_action(TTR("Node Removed"));

	for (const NodeRect &rect : node_rects) {
		if (rect.node_name == SCENE_NAME(Start) || rect.node_name == SCENE_NAME(End) || !selection.nodes.has(rect.node_name)) {
			continue;
		}

		undo_redo->add_do_method(state_machine.ptr(), "remove_node", rect.node_name);
		undo_redo->add_undo_method(state_machine.ptr(), "add_node", rect.node_name, state_machine->get_node(rect.node_name), state_machine->get_node_position(rect.node_name));

		// Removing a node drops its transitions, so undo has to put them back too.
		for (int i = 0; i < state_machine->get_transition_count(); i++) {
			const String from = state_machine->get_transition_from(i);
			const String to = state_machine->get_transition_to(i);
			if (from == rect.node_name || to == rect.node_name) {
				undo_redo->add_undo_method(state_machine.ptr(), "add_transition", from, to, state_machine->get_transition(i));
			}
		}
	}

	_queue_refresh(undo_redo);
	undo_redo->commit_action();
	updating = false;

	selection.connected.clear();
	selection.nodes.clear();
	selection.node = StringName();
	EditorNode::get_singleton()->push_item(state_machine.ptr(), "", true);
}

void AnimationNodeStateMachineEditor::_erase_transition() {
	Ref<AnimationNodeStateMachineTransition> transition = state_machine->get_transition(state_machine->find_transition(selection.transition_from, selection.transition_to));
	EditorUndoRedoManager *undo_redo = _start_action(TTR("Transition Removed"));
	undo_redo->add_do_method(state_machine.ptr(), "remove_transition", selection.transition_from, selection.transition_to);
	undo_redo->add_undo_method(state_machine.ptr(), "add_transition", selection.transition_from, selection.transition_to, transition);
	_queue_refresh(undo_redo);
	undo_redo->commit_action();
	updating = false;

	selection.drop_transition();
	EditorNode::get_singleton()->push_item(state_machine.ptr(), "", true);
}

void AnimationNodeStateMachineEditor::_name_edited(const String &in_text) {
	RETURN_IF(!StateMachineRules::is_valid_node_name(in_text));
	if (in_text == prev_name) {
		return;
	}

	const String name = StateMachineRules::rename_target(in_text, prev_name, [this](const String &in_taken) { return state_machine->has_node(in_taken); });
	if (name.is_empty()) {
		popups.rename->hide();
		return;
	}

	EditorUndoRedoManager *undo_redo = _start_action(TTR("Node Renamed"));
	undo_redo->add_do_method(state_machine.ptr(), "rename_node", prev_name, name);
	undo_redo->add_undo_method(state_machine.ptr(), "rename_node", name, prev_name);
	_queue_refresh(undo_redo);
	undo_redo->commit_action();
	popups.rename->hide();
	updating = false;

	selection.nodes.clear();
	selection.connected.clear();
	canvas.area->queue_redraw();
}

void AnimationNodeStateMachineEditor::_name_edited_focus_out() {
	if (updating) {
		return;
	}
	_name_edited(popups.rename_field->get_text());
}

void AnimationNodeStateMachineEditor::_add_node_with_transition(const String &in_name, const Ref<AnimationNode> &in_node) {
	EditorUndoRedoManager *undo_redo = _start_action(TTR("Add Node and Transition"));
	undo_redo->add_do_method(state_machine.ptr(), "add_node", in_name, in_node, add_node_pos);
	undo_redo->add_undo_method(state_machine.ptr(), "remove_node", in_name);
	link.to_node = in_name;
	_add_transition(true);
	_queue_refresh(undo_redo);
	undo_redo->commit_action();
	updating = false;

	canvas.area->queue_redraw();
}

/**************************************************************************/
/*  animation_state_machine_editor_playback.cpp                           */

#include "editor/animation/animation_state_machine_editor.h"
#include "scene/animation/animation_tree.h"

namespace {

// Steps from the edited machine toward the root until one owns a playback. Grouped machines
// do not, so the names of the machines left behind become part of the playback target.
bool find_playable_machine(AnimationTree *in_tree, Vector<String> &io_path, Vector<String> &out_left_behind, String &out_base_path) {
	while (true) {
		out_base_path = String("/").join(io_path);
		Ref<AnimationNodeStateMachine> machine = io_path.is_empty() ? Ref<AnimationNode>(in_tree->get_root_animation_node().ptr()) : in_tree->get_root_animation_node()->find_node_by_path(out_base_path);
		if (machine.is_null()) {
			return false;
		}
		if (machine->get_state_machine_type() != AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
			return true;
		}
		if (io_path.is_empty()) {
			return false;
		}
		const int last = io_path.size() - 1;
		out_left_behind.push_back(io_path[last]);
		io_path.remove_at(last);
	}
}

} // namespace

String AnimationNodeStateMachineEditor::_get_root_playback_path(String &out_node_directory) {
	AnimationTreeEditor *tree_editor = AnimationTreeEditor::get_singleton();
	Vector<String> path = tree_editor->get_edited_path();
	Vector<String> left_behind;
	String base_path;

	const bool found = !path.is_empty() && find_playable_machine(tree_editor->get_animation_tree(), path, left_behind, base_path);
	if (!found) {
		// A grouped machine has no playback. Asking for it makes the tree report which machine to use.
		out_node_directory = String();
		return tree_editor->get_base_path() + "playback";
	}

	left_behind.reverse();
	out_node_directory = String("/").join(left_behind);
	if (!left_behind.is_empty()) {
		out_node_directory += "/";
	}
	return path.is_empty() ? Animation::PARAMETERS_BASE_PATH + "playback" : Animation::PARAMETERS_BASE_PATH + base_path + "/playback";
}

Ref<AnimationNodeStateMachinePlayback> AnimationNodeStateMachineEditor::_playback_of(AnimationTree *in_tree) const {
	return in_tree->get(AnimationTreeEditor::get_singleton()->get_base_path() + "playback");
}

bool AnimationNodeStateMachineEditor::_is_line_stale(const TransitionLine &in_line, AnimationTree *in_tree, const String &in_base_path) const {
	const int index = state_machine->find_transition(in_line.from_node, in_line.to_node);
	if (index == -1) {
		return true;
	}

	Ref<AnimationNodeStateMachineTransition> transition = state_machine->get_transition(index);
	const AnimationNodeStateMachineTransition::AdvanceMode advance = transition->get_advance_mode();
	if (in_line.disabled != (advance == AnimationNodeStateMachineTransition::ADVANCE_MODE_DISABLED)) {
		return true;
	}
	// A condition that holds draws the line as auto advance too.
	if (in_line.auto_advance != (advance == AnimationNodeStateMachineTransition::ADVANCE_MODE_AUTO || in_line.advance_condition_state)) {
		return true;
	}
	if (in_line.advance_condition_name != transition->get_advance_condition_name() || in_line.mode != transition->get_switch_mode()) {
		return true;
	}

	const bool condition_on = in_line.advance_condition_name != StringName() && bool(in_tree->get(in_base_path + String(in_line.advance_condition_name)));
	return in_line.advance_condition_state != condition_on;
}

void AnimationNodeStateMachineEditor::_watch_playback() {
	AnimationTree *tree = AnimationTreeEditor::get_singleton()->get_animation_tree();
	if (!tree) {
		return;
	}

	const String base_path = AnimationTreeEditor::get_singleton()->get_base_path();
	for (const TransitionLine &line : transition_lines) {
		if (_is_line_stale(line, tree, base_path)) {
			canvas.area->queue_redraw();
			break;
		}
	}

	watch.now = StateMachineRules::sample_playback(_playback_of(tree));
	if (watch.now.needs_redraw_after(watch.seen)) {
		canvas.area->queue_redraw();
		watch.seen = watch.now;
		canvas.play_pos->queue_redraw();
	}

	_follow_nested_playback(tree);

	if (watch.shown_play_pos != watch.now.play_pos || watch.shown_fade_from_pos != watch.now.fade_from_pos) {
		watch.shown_play_pos = watch.now.play_pos;
		watch.shown_fade_from_pos = watch.now.fade_from_pos;
		canvas.play_pos->queue_redraw();
	}
}

void AnimationNodeStateMachineEditor::_follow_nested_playback(AnimationTree *in_tree) {
	const StringName &current = watch.now.current;
	if (current == StringName() || !state_machine->has_node(current)) {
		return;
	}

	// Inside a nested machine the clip that plays is the one of its innermost current state.
	const String base_path = AnimationTreeEditor::get_singleton()->get_base_path();
	String path = current;
	Ref<AnimationNodeStateMachine> machine = state_machine->get_node(path);
	Ref<AnimationNodeStateMachinePlayback> innermost;

	while (machine.is_valid()) {
		Ref<AnimationNodeStateMachinePlayback> level = in_tree->get(base_path + path + "/playback");
		if (level.is_null()) {
			break;
		}
		innermost = level;
		const StringName child = level->get_current_node();
		path += "/" + child;
		if (!machine->has_node(child)) {
			break;
		}
		machine = machine->get_node(child);
	}

	if (innermost.is_valid()) {
		watch.now.play_pos = innermost->get_current_play_pos();
		watch.now.length = innermost->get_current_length();
	}
}

void AnimationNodeStateMachineEditor::_draw_progress_all() {
	AnimationTree *tree = AnimationTreeEditor::get_singleton()->get_animation_tree();
	if (!tree) {
		return;
	}

	Ref<AnimationNodeStateMachinePlayback> playback = _playback_of(tree);
	if (playback.is_null() || !playback->is_playing()) {
		return;
	}

	_draw_progress(playback->get_current_node(), StateMachineRules::progress_ratio(watch.now.play_pos, watch.now.length));
	_draw_progress(playback->get_fading_from_node(), StateMachineRules::progress_ratio(watch.now.fade_from_pos, watch.now.fade_from_length));
}

void AnimationNodeStateMachineEditor::_draw_progress(const StringName &in_name, float in_ratio) {
	if (in_name == SCENE_NAME(Start) || in_name == SCENE_NAME(End) || in_name == StringName()) {
		return;
	}

	const int index = StateMachineRules::index_of_node(node_rects, in_name);
	// A box with an editor holds a blend tree or a machine, not a single clip, so it has no progress line.
	if (index == -1 || node_rects[index].can_edit) {
		return;
	}

	const StateMachineRules::ProgressLine span = StateMachineRules::progress_span(node_rects[index]);
	canvas.play_pos->draw_line(span.from, span.to, theme_cache.progress_back_color, 2);
	canvas.play_pos->draw_line(span.from, span.from.lerp(span.to, in_ratio), theme_cache.progress_color, 2);
}

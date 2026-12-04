/**************************************************************************/
/*  animation_node_state_machine_playback.cpp                             */

#include "core/object/class_registry.h"
#include "scene/animation/animation_node_state_machine.h"

bool AnimationNodeStateMachinePlayback::_is_group(const Ref<AnimationNodeStateMachine> &in_machine) {
	return in_machine.is_valid() && in_machine->get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED;
}

void AnimationNodeStateMachinePlayback::travel(const StringName &in_state_arg, bool in_reset_on_teleport) {
	RETURN_IF_EDITOR_MSG(is_grouped, "Grouped AnimationNodeStateMachinePlayback must be handled by parent AnimationNodeStateMachinePlayback. You need to retrieve the parent Root/Nested AnimationNodeStateMachine.");
	RETURN_IF_EDITOR_MSG(String(in_state_arg).contains("/Start") || String(in_state_arg).contains("/End"), "Grouped AnimationNodeStateMachinePlayback doesn't allow to play Start/End directly. Instead, play the prev or next state of group in the parent AnimationNodeStateMachine.");
	_travel_main(in_state_arg, in_reset_on_teleport);
}

void AnimationNodeStateMachinePlayback::start(const StringName &in_state_arg, bool in_reset) {
	RETURN_IF_EDITOR_MSG(is_grouped, "Grouped AnimationNodeStateMachinePlayback must be handled by parent AnimationNodeStateMachinePlayback. You need to retrieve the parent Root/Nested AnimationNodeStateMachine.");
	RETURN_IF_EDITOR_MSG(String(in_state_arg).contains("/Start") || String(in_state_arg).contains("/End"), "Grouped AnimationNodeStateMachinePlayback doesn't allow to play Start/End directly. Instead, play the prev or next state of group in the parent AnimationNodeStateMachine.");
	_start_main(in_state_arg, in_reset);
}

void AnimationNodeStateMachinePlayback::next() {
	RETURN_IF_EDITOR_MSG(is_grouped, "Grouped AnimationNodeStateMachinePlayback must be handled by parent AnimationNodeStateMachinePlayback. You need to retrieve the parent Root/Nested AnimationNodeStateMachine.");
	_next_main();
}

void AnimationNodeStateMachinePlayback::stop() {
	RETURN_IF_EDITOR_MSG(is_grouped, "Grouped AnimationNodeStateMachinePlayback must be handled by parent AnimationNodeStateMachinePlayback. You need to retrieve the parent Root/Nested AnimationNodeStateMachine.");
	_stop_main();
}

void AnimationNodeStateMachinePlayback::_travel_main(const StringName &in_state_arg, bool in_reset_on_teleport) {
	requests.travel = in_state_arg;
	requests.rewind_on_teleport = in_reset_on_teleport;
	requests.stop = false;
}

void AnimationNodeStateMachinePlayback::_start_main(const StringName &in_state_arg, bool in_reset) {
	// A start overrides any travel still under way.
	requests.travel = StringName();
	path.clear();
	requests.rewind = in_reset;
	requests.start = in_state_arg;
	requests.stop = false;
}

void AnimationNodeStateMachinePlayback::_next_main() {
	requests.next = true;
}

void AnimationNodeStateMachinePlayback::_stop_main() {
	requests.stop = true;
}

bool AnimationNodeStateMachinePlayback::is_playing() const {
	return playing;
}

bool AnimationNodeStateMachinePlayback::is_end() const {
	// Still ending while the last state fades out.
	return active.name == SCENE_NAME(End) && fade.from == StringName();
}

StringName AnimationNodeStateMachinePlayback::get_current_node() const {
	return active.name;
}

StringName AnimationNodeStateMachinePlayback::get_fading_from_node() const {
	return fade.from;
}

Vector<StringName> AnimationNodeStateMachinePlayback::get_travel_path() const {
	return path;
}

TypedArray<StringName> AnimationNodeStateMachinePlayback::_get_travel_path() const {
	return Variant(get_travel_path()).operator Array();
}

float AnimationNodeStateMachinePlayback::get_current_play_pos() const {
	return active.timing.position;
}

float AnimationNodeStateMachinePlayback::get_current_length() const {
	return active.timing.length;
}

float AnimationNodeStateMachinePlayback::get_fading_from_play_pos() const {
	return fade.from_timing.position;
}

float AnimationNodeStateMachinePlayback::get_fading_from_length() const {
	return fade.from_timing.length;
}

float AnimationNodeStateMachinePlayback::get_fading_time() const {
	return fade.duration;
}

float AnimationNodeStateMachinePlayback::get_fading_pos() const {
	return fade.elapsed;
}

void AnimationNodeStateMachinePlayback::clear_path() {
	path.clear();
}

void AnimationNodeStateMachinePlayback::push_path(const StringName &in_state_arg) {
	path.push_back(in_state_arg);
}

void AnimationNodeStateMachinePlayback::_set_grouped(bool in_is_grouped) {
	is_grouped = in_is_grouped;
}

void AnimationNodeStateMachinePlayback::_set_base_path(const String &in_base_path) {
	base_path = in_base_path;
}

void AnimationNodeStateMachinePlayback::_start(const Frame &in_frame) {
	playing = true;
	_set_current(in_frame, requests.start != StringName() ? requests.start : SCENE_NAME(Start));
	requests.teleport = true;
	requests.stop = false;
	requests.start = StringName();
}

void AnimationNodeStateMachinePlayback::_set_current(const Frame &in_frame, const StringName &in_state_arg) {
	active.name = in_state_arg;
	active.entry.unref();
	active.exit.unref();
	if (active.name == StringName()) {
		return;
	}

	AnimationTree *tree = in_frame.process_state.tree;
	Ref<AnimationNodeStateMachine> anodesm = in_frame.machine->find_node_by_path(active.name);
	if (anodesm.is_null()) {
		_signal_state_change(tree, active.name, true);
		return;
	}

	const Vector<int> entries = in_frame.machine->find_transition_to(active.name);
	if (entries.size()) {
		active.entry = in_frame.machine->get_transition(entries[0]);
	}
	const Vector<int> exits = in_frame.machine->find_transition_from(active.name);
	if (exits.size()) {
		active.exit = in_frame.machine->get_transition(exits[0]);
	}

	// A grouped machine never signals for itself: its states do.
	if (_is_group(anodesm)) {
		_report_group_wiring(anodesm, entries.size(), exits.size());
	} else {
		_signal_state_change(tree, active.name, true);
	}
}

// A grouped machine borrows the transitions around it, so the counts on both sides have to match.
void AnimationNodeStateMachinePlayback::_report_group_wiring(const Ref<AnimationNodeStateMachine> &in_group, int in_entry_count, int in_exit_count) const {
	const int inner_entries = in_group->find_transition_from(SCENE_NAME(Start)).size();
	const int inner_exits = in_group->find_transition_to(SCENE_NAME(End)).size();
	if (in_entry_count > 1) {
		PRINT_EDITOR_WARNING("There are two or more transitions to the Grouped AnimationNodeStateMachine in AnimationNodeStateMachine: " + base_path + ", which may result in unintended transitions.");
	}
	if (in_exit_count > 1) {
		PRINT_EDITOR_WARNING("There are two or more transitions from the Grouped AnimationNodeStateMachine in AnimationNodeStateMachine: " + base_path + ", which may result in unintended transitions.");
	}
	if (inner_entries > 1) {
		PRINT_EDITOR_WARNING("There are two or more transitions from the Start of Grouped AnimationNodeStateMachine in AnimationNodeStateMachine: " + base_path + active.name + ", which may result in unintended transitions.");
	}
	if (inner_exits > 1) {
		PRINT_EDITOR_WARNING("There are two or more transitions to the End of Grouped AnimationNodeStateMachine in AnimationNodeStateMachine: " + base_path + active.name + ", which may result in unintended transitions.");
	}
	if (inner_entries != in_entry_count) {
		PRINT_EDITOR_ERROR("There is a mismatch in the number of start transitions in and out of the Grouped AnimationNodeStateMachine on AnimationNodeStateMachine: " + base_path + active.name + ".");
	}
	if (inner_exits != in_exit_count) {
		PRINT_EDITOR_ERROR("There is a mismatch in the number of end transitions in and out of the Grouped AnimationNodeStateMachine on AnimationNodeStateMachine: " + base_path + active.name + ".");
	}
}

void AnimationNodeStateMachinePlayback::_clear_fading(const Frame &in_frame, const StringName &in_state_arg) {
	if (!in_state_arg.is_empty() && !_is_group(in_frame.machine->get_node(in_state_arg))) {
		_signal_state_change(in_frame.process_state.tree, in_state_arg, false);
	}
	fade.from = StringName();
	fade.from_timing = AnimationNode::NodeTimeInfo();
}

void AnimationNodeStateMachinePlayback::_signal_state_change(AnimationTree *in_animation_tree, const StringName &in_state_arg, bool in_started) {
	// A grouped machine also reports through its parent, as "<group>/<state>".
	if (is_grouped && in_animation_tree && in_state_arg != SCENE_NAME(Start) && in_state_arg != SCENE_NAME(End)) {
		const Ref<AnimationNodeStateMachinePlayback> parent = _get_parent_playback(in_animation_tree);
		if (parent.is_valid()) {
			const String group = base_path.substr(base_path.rfind_char('/', base_path.length() - 2) + 1);
			parent->_signal_state_change(in_animation_tree, group + in_state_arg, in_started);
		}
	}
	emit_signal(in_started ? SCENE_NAME(state_started) : SCENE_NAME(state_finished), in_state_arg);
}

void AnimationNodeStateMachinePlayback::register_members() {
	ClassRegistry::bind_method(D_METHOD("travel", "to_node", "reset_on_teleport"), &AnimationNodeStateMachinePlayback::travel, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("start", "node", "reset"), &AnimationNodeStateMachinePlayback::start, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("next"), &AnimationNodeStateMachinePlayback::next);
	ClassRegistry::bind_method(D_METHOD("stop"), &AnimationNodeStateMachinePlayback::stop);
	ClassRegistry::bind_method(D_METHOD("is_playing"), &AnimationNodeStateMachinePlayback::is_playing);
	ClassRegistry::bind_method(D_METHOD("get_current_node"), &AnimationNodeStateMachinePlayback::get_current_node);
	ClassRegistry::bind_method(D_METHOD("get_current_play_position"), &AnimationNodeStateMachinePlayback::get_current_play_pos);
	ClassRegistry::bind_method(D_METHOD("get_current_length"), &AnimationNodeStateMachinePlayback::get_current_length);
	ClassRegistry::bind_method(D_METHOD("get_fading_from_node"), &AnimationNodeStateMachinePlayback::get_fading_from_node);
	ClassRegistry::bind_method(D_METHOD("get_fading_from_play_position"), &AnimationNodeStateMachinePlayback::get_fading_from_play_pos);
	ClassRegistry::bind_method(D_METHOD("get_fading_from_length"), &AnimationNodeStateMachinePlayback::get_fading_from_length);
	ClassRegistry::bind_method(D_METHOD("get_fading_position"), &AnimationNodeStateMachinePlayback::get_fading_pos);
	ClassRegistry::bind_method(D_METHOD("get_fading_length"), &AnimationNodeStateMachinePlayback::get_fading_time);
	ClassRegistry::bind_method(D_METHOD("get_travel_path"), &AnimationNodeStateMachinePlayback::_get_travel_path);

	ADD_SIGNAL(MethodInfo(SCENE_NAME(state_started), PropertyInfo(Variant::STRING_NAME, "state")));
	ADD_SIGNAL(MethodInfo(SCENE_NAME(state_finished), PropertyInfo(Variant::STRING_NAME, "state")));
}

AnimationNodeStateMachinePlayback::AnimationNodeStateMachinePlayback() {
	set_local_to_scene(true); // Only one per instantiated scene.
}

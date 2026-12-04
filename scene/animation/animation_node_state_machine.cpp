/**************************************************************************/
/*  animation_node_state_machine.cpp                                      */

#include "animation_node_state_machine.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

/////////////////////////////////////////////////

void AnimationNodeStateMachineTransition::set_switch_mode(SwitchMode in_mode) {
	switch_mode = in_mode;
}

AnimationNodeStateMachineTransition::SwitchMode AnimationNodeStateMachineTransition::get_switch_mode() const {
	return switch_mode;
}

void AnimationNodeStateMachineTransition::set_advance_mode(AdvanceMode in_mode) {
	advance_mode = in_mode;
}

AnimationNodeStateMachineTransition::AdvanceMode AnimationNodeStateMachineTransition::get_advance_mode() const {
	return advance_mode;
}

void AnimationNodeStateMachineTransition::set_advance_condition(const StringName &in_condition) {
	String cs = in_condition;
	RETURN_IF(cs.contains_char('/') || cs.contains_char(':'));
	advance_condition = in_condition;
	if (!cs.is_empty()) {
		advance_condition_name = "conditions/" + cs;
	} else {
		advance_condition_name = StringName();
	}
	emit_signal(CACHED_NAME("advance_condition_changed"));
}

StringName AnimationNodeStateMachineTransition::get_advance_condition() const {
	return advance_condition;
}

StringName AnimationNodeStateMachineTransition::get_advance_condition_name() const {
	return advance_condition_name;
}

void AnimationNodeStateMachineTransition::set_advance_expression(const String &in_expression) {
	advance_expression = in_expression;

	String advance_expression_stripped = advance_expression.strip_edges();
	if (advance_expression_stripped == String()) {
		expression.unref();
		return;
	}

	if (expression.is_null()) {
		expression.instantiate();
	}

	expression->parse(advance_expression_stripped);
}

String AnimationNodeStateMachineTransition::get_advance_expression() const {
	return advance_expression;
}

void AnimationNodeStateMachineTransition::set_xfade_time(float in_xfade) {
	RETURN_IF(in_xfade < 0);
	xfade_time = in_xfade;
	emit_changed();
}

float AnimationNodeStateMachineTransition::get_xfade_time() const {
	return xfade_time;
}

void AnimationNodeStateMachineTransition::set_xfade_curve(const Ref<Curve> &in_curve) {
	xfade_curve = in_curve;
	emit_changed();
}

Ref<Curve> AnimationNodeStateMachineTransition::get_xfade_curve() const {
	return xfade_curve;
}

void AnimationNodeStateMachineTransition::set_break_loop_at_end(bool in_enable) {
	break_loop_at_end = in_enable;
	emit_changed();
}

bool AnimationNodeStateMachineTransition::is_loop_broken_at_end() const {
	return break_loop_at_end;
}

void AnimationNodeStateMachineTransition::set_reset(bool in_reset) {
	reset = in_reset;
	emit_changed();
}

bool AnimationNodeStateMachineTransition::is_reset() const {
	return reset;
}

void AnimationNodeStateMachineTransition::set_priority(int in_priority) {
	priority = in_priority;
	emit_changed();
}

int AnimationNodeStateMachineTransition::get_priority() const {
	return priority;
}

void AnimationNodeStateMachineTransition::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_switch_mode", "mode"), &AnimationNodeStateMachineTransition::set_switch_mode);
	ClassRegistry::bind_method(D_METHOD("get_switch_mode"), &AnimationNodeStateMachineTransition::get_switch_mode);

	ClassRegistry::bind_method(D_METHOD("set_advance_mode", "mode"), &AnimationNodeStateMachineTransition::set_advance_mode);
	ClassRegistry::bind_method(D_METHOD("get_advance_mode"), &AnimationNodeStateMachineTransition::get_advance_mode);

	ClassRegistry::bind_method(D_METHOD("set_advance_condition", "name"), &AnimationNodeStateMachineTransition::set_advance_condition);
	ClassRegistry::bind_method(D_METHOD("get_advance_condition"), &AnimationNodeStateMachineTransition::get_advance_condition);

	ClassRegistry::bind_method(D_METHOD("set_xfade_time", "secs"), &AnimationNodeStateMachineTransition::set_xfade_time);
	ClassRegistry::bind_method(D_METHOD("get_xfade_time"), &AnimationNodeStateMachineTransition::get_xfade_time);

	ClassRegistry::bind_method(D_METHOD("set_xfade_curve", "curve"), &AnimationNodeStateMachineTransition::set_xfade_curve);
	ClassRegistry::bind_method(D_METHOD("get_xfade_curve"), &AnimationNodeStateMachineTransition::get_xfade_curve);

	ClassRegistry::bind_method(D_METHOD("set_break_loop_at_end", "enable"), &AnimationNodeStateMachineTransition::set_break_loop_at_end);
	ClassRegistry::bind_method(D_METHOD("is_loop_broken_at_end"), &AnimationNodeStateMachineTransition::is_loop_broken_at_end);

	ClassRegistry::bind_method(D_METHOD("set_reset", "reset"), &AnimationNodeStateMachineTransition::set_reset);
	ClassRegistry::bind_method(D_METHOD("is_reset"), &AnimationNodeStateMachineTransition::is_reset);

	ClassRegistry::bind_method(D_METHOD("set_priority", "priority"), &AnimationNodeStateMachineTransition::set_priority);
	ClassRegistry::bind_method(D_METHOD("get_priority"), &AnimationNodeStateMachineTransition::get_priority);

	ClassRegistry::bind_method(D_METHOD("set_advance_expression", "text"), &AnimationNodeStateMachineTransition::set_advance_expression);
	ClassRegistry::bind_method(D_METHOD("get_advance_expression"), &AnimationNodeStateMachineTransition::get_advance_expression);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "xfade_time", PROPERTY_HINT_RANGE, "0,240,0.01,suffix:s"), "set_xfade_time", "get_xfade_time");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "xfade_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_xfade_curve", "get_xfade_curve");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "break_loop_at_end"), "set_break_loop_at_end", "is_loop_broken_at_end");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "reset"), "set_reset", "is_reset");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "priority", PROPERTY_HINT_RANGE, "0,32,1"), "set_priority", "get_priority");
	ADD_GROUP("Switch", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "switch_mode", PROPERTY_HINT_ENUM, "Immediate,Sync,At End"), "set_switch_mode", "get_switch_mode");
	ADD_GROUP("Advance", "advance_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "advance_mode", PROPERTY_HINT_ENUM, "Disabled,Enabled,Auto"), "set_advance_mode", "get_advance_mode");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "advance_condition"), "set_advance_condition", "get_advance_condition");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "advance_expression", PROPERTY_HINT_EXPRESSION, ""), "set_advance_expression", "get_advance_expression");

	BIND_ENUM_VALUE(SWITCH_MODE_IMMEDIATE);
	BIND_ENUM_VALUE(SWITCH_MODE_SYNC);
	BIND_ENUM_VALUE(SWITCH_MODE_AT_END);

	BIND_ENUM_VALUE(ADVANCE_MODE_DISABLED);
	BIND_ENUM_VALUE(ADVANCE_MODE_ENABLED);
	BIND_ENUM_VALUE(ADVANCE_MODE_AUTO);

	ADD_SIGNAL(MethodInfo("advance_condition_changed"));
}

AnimationNodeStateMachineTransition::AnimationNodeStateMachineTransition() {
}

////////////////////////////////////////////////////////

void AnimationNodeStateMachinePlayback::_set_current(AnimationNode::ProcessState &in_process_state, AnimationNodeStateMachine *in_state_machine, const StringName &in_state_arg) {
	current = in_state_arg;
	if (current == StringName()) {
		group_start_transition = Ref<AnimationNodeStateMachineTransition>();
		group_end_transition = Ref<AnimationNodeStateMachineTransition>();
		return;
	}

	AnimationTree *tree = in_process_state.tree;
	Ref<AnimationNodeStateMachine> anodesm = in_state_machine->find_node_by_path(current);
	if (anodesm.is_null()) {
		group_start_transition = Ref<AnimationNodeStateMachineTransition>();
		group_end_transition = Ref<AnimationNodeStateMachineTransition>();
		_signal_state_change(tree, current, true);
		return;
	}

	Vector<int> indices = in_state_machine->find_transition_to(current);
	int group_start_size = indices.size();
	if (group_start_size) {
		group_start_transition = in_state_machine->get_transition(indices[0]);
	} else {
		group_start_transition = Ref<AnimationNodeStateMachineTransition>();
	}

	indices = in_state_machine->find_transition_from(current);
	int group_end_size = indices.size();
	if (group_end_size) {
		group_end_transition = in_state_machine->get_transition(indices[0]);
	} else {
		group_end_transition = Ref<AnimationNodeStateMachineTransition>();
	}

	// Validation.
	if (anodesm->get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
		indices = anodesm->find_transition_from(SCENE_NAME(Start));
		int anodesm_start_size = indices.size();
		indices = anodesm->find_transition_to(SCENE_NAME(End));
		int anodesm_end_size = indices.size();
		if (group_start_size > 1) {
			PRINT_EDITOR_WARNING("There are two or more transitions to the Grouped AnimationNodeStateMachine in AnimationNodeStateMachine: " + base_path + ", which may result in unintended transitions.");
		}
		if (group_end_size > 1) {
			PRINT_EDITOR_WARNING("There are two or more transitions from the Grouped AnimationNodeStateMachine in AnimationNodeStateMachine: " + base_path + ", which may result in unintended transitions.");
		}
		if (anodesm_start_size > 1) {
			PRINT_EDITOR_WARNING("There are two or more transitions from the Start of Grouped AnimationNodeStateMachine in AnimationNodeStateMachine: " + base_path + current + ", which may result in unintended transitions.");
		}
		if (anodesm_end_size > 1) {
			PRINT_EDITOR_WARNING("There are two or more transitions to the End of Grouped AnimationNodeStateMachine in AnimationNodeStateMachine: " + base_path + current + ", which may result in unintended transitions.");
		}
		if (anodesm_start_size != group_start_size) {
			PRINT_EDITOR_ERROR("There is a mismatch in the number of start transitions in and out of the Grouped AnimationNodeStateMachine on AnimationNodeStateMachine: " + base_path + current + ".");
		}
		if (anodesm_end_size != group_end_size) {
			PRINT_EDITOR_ERROR("There is a mismatch in the number of end transitions in and out of the Grouped AnimationNodeStateMachine on AnimationNodeStateMachine: " + base_path + current + ".");
		}
	} else {
		_signal_state_change(tree, current, true);
	}
}

void AnimationNodeStateMachinePlayback::_set_grouped(bool in_is_grouped) {
	is_grouped = in_is_grouped;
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
	travel_request = in_state_arg;
	reset_request_on_teleport = in_reset_on_teleport;
	stop_request = false;
}

void AnimationNodeStateMachinePlayback::_start_main(const StringName &in_state_arg, bool in_reset) {
	travel_request = StringName();
	path.clear();
	reset_request = in_reset;
	start_request = in_state_arg;
	stop_request = false;
}

void AnimationNodeStateMachinePlayback::_next_main() {
	next_request = true;
}

void AnimationNodeStateMachinePlayback::_stop_main() {
	stop_request = true;
}

bool AnimationNodeStateMachinePlayback::is_playing() const {
	return playing;
}

bool AnimationNodeStateMachinePlayback::is_end() const {
	return current == SCENE_NAME(End) && fading_from == StringName();
}

StringName AnimationNodeStateMachinePlayback::get_current_node() const {
	return current;
}

StringName AnimationNodeStateMachinePlayback::get_fading_from_node() const {
	return fading_from;
}

Vector<StringName> AnimationNodeStateMachinePlayback::get_travel_path() const {
	return path;
}

TypedArray<StringName> AnimationNodeStateMachinePlayback::_get_travel_path() const {
	return Variant(get_travel_path()).operator Array();
}

float AnimationNodeStateMachinePlayback::get_current_play_pos() const {
	return current_nti.position;
}

float AnimationNodeStateMachinePlayback::get_current_length() const {
	return current_nti.length;
}

float AnimationNodeStateMachinePlayback::get_fading_from_play_pos() const {
	return fadeing_from_nti.position;
}

float AnimationNodeStateMachinePlayback::get_fading_from_length() const {
	return fadeing_from_nti.length;
}

float AnimationNodeStateMachinePlayback::get_fading_time() const {
	return fading_time;
}

float AnimationNodeStateMachinePlayback::get_fading_pos() const {
	return fading_pos;
}

bool _is_grouped_state_machine(const Ref<AnimationNodeStateMachine> in_node_arg) {
	return in_node_arg.is_valid() && in_node_arg->get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED;
}

void AnimationNodeStateMachinePlayback::_clear_fading(AnimationNode::ProcessState &in_process_state, AnimationNodeStateMachine *in_state_machine, const StringName &in_state_arg) {
	if (!in_state_arg.is_empty() && !_is_grouped_state_machine(in_state_machine->get_node(in_state_arg))) {
		_signal_state_change(in_process_state.tree, in_state_arg, false);
	}
	fading_from = StringName();
	fadeing_from_nti = AnimationNode::NodeTimeInfo();
}

void AnimationNodeStateMachinePlayback::_signal_state_change(AnimationTree *in_animation_tree, const StringName &in_state_arg, bool in_started) {
	if (is_grouped && in_animation_tree && in_state_arg != SCENE_NAME(Start) && in_state_arg != SCENE_NAME(End)) {
		AnimationNodeStateMachinePlayback *parent_playback = *_get_parent_playback(in_animation_tree);
		if (parent_playback) {
			String prefix = base_path.substr(base_path.rfind_char('/', base_path.length() - 2) + 1);
			parent_playback->_signal_state_change(in_animation_tree, prefix + in_state_arg, in_started);
		}
	}
	emit_signal(in_started ? SCENE_NAME(state_started) : SCENE_NAME(state_finished), in_state_arg);
}

void AnimationNodeStateMachinePlayback::_clear_path_children(AnimationNode::ProcessState &in_process_state, AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine, bool in_test_only) {
	LocalVector<AnimationNode::ChildNode> child_nodes;
	in_state_machine->get_child_nodes(&child_nodes);
	for (const AnimationNode::ChildNode &child_node : child_nodes) {
		Ref<AnimationNodeStateMachine> anodesm = child_node.node;
		if (_is_grouped_state_machine(anodesm)) {
			Ref<AnimationNodeStateMachinePlayback> playback = in_tree_arg->get(base_path + child_node.name + "/playback");
			RETURN_IF(playback.is_null());
			playback->_set_base_path(base_path + child_node.name + "/");
			if (in_test_only) {
				playback = playback->duplicate();
			}
			playback->path.clear();
			playback->_clear_path_children(in_process_state, in_tree_arg, anodesm.ptr(), in_test_only);
			if (current != child_node.name) {
				playback->_start(in_process_state, anodesm.ptr()); // Can restart.
			}
		}
	}
}

void AnimationNodeStateMachinePlayback::_start_children(AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine, const String &in_path, bool in_test_only) {
	if (in_state_machine->get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
		return; // This function must be fired only by the top state machine, do nothing in child state machine.
	}
	Vector<String> temp_path = in_path.split("/");
	if (temp_path.size() > 1) {
		for (int i = 1; i < temp_path.size(); i++) {
			String concatenated;
			for (int j = 0; j < i; j++) {
				concatenated += temp_path[j] + (j == i - 1 ? "" : "/");
			}
			Ref<AnimationNodeStateMachine> anodesm = in_state_machine->find_node_by_path(concatenated);
			if (anodesm.is_valid() && anodesm->get_state_machine_type() != AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
				RETURN_AFTER_ERROR_MSG("Root/Nested AnimationNodeStateMachine can't have path from parent AnimationNodeStateMachine.");
			}
			Ref<AnimationNodeStateMachinePlayback> playback = in_tree_arg->get(base_path + concatenated + "/playback");
			RETURN_IF(playback.is_null());
			playback->_set_base_path(base_path + concatenated + "/");
			if (in_test_only) {
				playback = playback->duplicate();
			}
			playback->_start_main(temp_path[i], i == temp_path.size() - 1 ? reset_request : false);
		}
		reset_request = false;
	}
}

bool AnimationNodeStateMachinePlayback::_travel_children(AnimationNode::ProcessState &in_process_state, AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine, const String &in_path, bool in_is_allow_transition_to_self, bool in_is_parent_same_state, bool in_test_only) {
	if (in_state_machine->get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
		return false; // This function must be fired only by the top state machine, do nothing in child state machine.
	}
	Vector<String> temp_path = in_path.split("/");
	Vector<ChildStateMachineInfo> children;

	bool found_route = true;
	bool is_parent_same_state = in_is_parent_same_state;
	if (temp_path.size() > 1) {
		for (int i = 1; i < temp_path.size(); i++) {
			String concatenated;
			for (int j = 0; j < i; j++) {
				concatenated += temp_path[j] + (j == i - 1 ? "" : "/");
			}

			Ref<AnimationNodeStateMachine> anodesm = in_state_machine->find_node_by_path(concatenated);
			if (anodesm.is_valid() && anodesm->get_state_machine_type() != AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
				RETURN_VALUE_AFTER_ERROR_MSG(false, "Root/Nested AnimationNodeStateMachine can't have path from parent AnimationNodeStateMachine.");
			}
			Ref<AnimationNodeStateMachinePlayback> playback = in_tree_arg->get(base_path + concatenated + "/playback");
			RETURN_VALUE_IF(playback.is_null(), false);
			playback->_set_base_path(base_path + concatenated + "/");
			if (in_test_only) {
				playback = playback->duplicate();
			}
			if (!playback->is_playing()) {
				playback->_start(in_process_state, anodesm.ptr());
			}
			ChildStateMachineInfo child_info;
			child_info.playback = playback;

			// Process for the case that parent state is changed.
			bool child_found_route = true;
			bool is_current_same_state = temp_path[i] == playback->get_current_node();
			if (!is_parent_same_state) {
				// Force travel to end current child state machine.
				String child_path = "/" + playback->get_current_node();
				while (true) {
					Ref<AnimationNodeStateMachine> child_anodesm = in_state_machine->find_node_by_path(concatenated + child_path);
					if (child_anodesm.is_null() || child_anodesm->get_state_machine_type() != AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
						break;
					}
					Ref<AnimationNodeStateMachinePlayback> child_playback = in_tree_arg->get(base_path + concatenated + child_path + "/playback");
					RETURN_VALUE_IF(child_playback.is_null(), false);
					child_playback->_set_base_path(base_path + concatenated + "/");
					if (in_test_only) {
						child_playback = child_playback->duplicate();
					}
					child_playback->_travel_main(SCENE_NAME(End));
					child_found_route &= child_playback->_travel(in_process_state, in_tree_arg, child_anodesm.ptr(), false, in_test_only);
					child_path += "/" + child_playback->get_current_node();
				}
				// Force restart target state machine.
				playback->_start(in_process_state, anodesm.ptr());
			}
			is_parent_same_state = is_current_same_state;

			bool is_deepest_state = i == temp_path.size() - 1;
			child_info.is_reset = is_deepest_state ? reset_request_on_teleport : false;
			playback->_travel_main(temp_path[i], child_info.is_reset);
			if (playback->_make_travel_path(in_process_state, in_tree_arg, anodesm.ptr(), is_deepest_state ? in_is_allow_transition_to_self : false, child_info.path, in_test_only)) {
				found_route &= child_found_route;
			} else {
				child_info.path.push_back(temp_path[i]);
				found_route = false;
			}
			children.push_back(child_info);
		}
		reset_request_on_teleport = false;
	}

	if (found_route) {
		for (int i = 0; i < children.size(); i++) {
			children.write[i].playback->clear_path();
			for (int j = 0; j < children[i].path.size(); j++) {
				children.write[i].playback->push_path(children[i].path[j]);
			}
		}
	} else {
		for (int i = 0; i < children.size(); i++) {
			children.write[i].playback->_travel_main(StringName(), children[i].is_reset); // Clear travel.
			if (children[i].path.size()) {
				children.write[i].playback->_start_main(children[i].path[children[i].path.size() - 1], children[i].is_reset);
			}
		}
	}
	return found_route;
}

void AnimationNodeStateMachinePlayback::_start(AnimationNode::ProcessState &in_process_state, AnimationNodeStateMachine *in_state_machine) {
	playing = true;
	_set_current(in_process_state, in_state_machine, start_request != StringName() ? start_request : SCENE_NAME(Start));
	teleport_request = true;
	stop_request = false;
	start_request = StringName();
}

bool AnimationNodeStateMachinePlayback::_travel(AnimationNode::ProcessState &in_process_state, AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine, bool in_is_allow_transition_to_self, bool in_test_only) {
	return _make_travel_path(in_process_state, in_tree_arg, in_state_machine, in_is_allow_transition_to_self, path, in_test_only);
}

String AnimationNodeStateMachinePlayback::_validate_path(AnimationNodeStateMachine *in_state_machine, const String &in_path) {
	if (in_state_machine->get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
		return in_path; // Grouped state machine doesn't allow validate-able request.
	}
	String target = in_path;
	Ref<AnimationNodeStateMachine> anodesm = in_state_machine->find_node_by_path(target);
	while (anodesm.is_valid() && anodesm->get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
		Vector<int> indices = anodesm->find_transition_from(SCENE_NAME(Start));
		if (indices.size()) {
			target = target + "/" + anodesm->get_transition_to(indices[0]); // Find next state of Start.
		} else {
			break; // There is no transition in Start state of grouped state machine.
		}
		anodesm = in_state_machine->find_node_by_path(target);
	}
	return target;
}

bool AnimationNodeStateMachinePlayback::_make_travel_path(AnimationNode::ProcessState &in_process_state, AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine, bool in_is_allow_transition_to_self, Vector<StringName> &out_path_arg, bool in_test_only) {
	StringName travel = travel_request;
	travel_request = StringName();

	if (!playing) {
		_start(in_process_state, in_state_machine);
	}

	RETURN_VALUE_IF(!in_state_machine->states.has(travel), false);
	RETURN_VALUE_IF(!in_state_machine->states.has(current), false);

	if (current == travel) {
		return !in_is_allow_transition_to_self;
	}

	Vector<StringName> new_path;

	Vector2 current_pos = in_state_machine->states[current].position;
	Vector2 target_pos = in_state_machine->states[travel].position;

	bool found_route = false;
	HashMap<StringName, AStarCost> cost_map;

	List<int> open_list;

	// Build open list.
	for (int i = 0; i < in_state_machine->transitions.size(); i++) {
		if (in_state_machine->transitions[i].transition->get_advance_mode() == AnimationNodeStateMachineTransition::ADVANCE_MODE_DISABLED) {
			continue;
		}

		if (in_state_machine->transitions[i].from == current) {
			open_list.push_back(i);
			float cost = in_state_machine->states[in_state_machine->transitions[i].to].position.distance_to(current_pos);
			cost *= in_state_machine->transitions[i].transition->get_priority();
			AStarCost ap;
			ap.prev = current;
			ap.distance = cost;
			cost_map[in_state_machine->transitions[i].to] = ap;

			if (in_state_machine->transitions[i].to == travel) { // Prematurely found it! :D
				found_route = true;
				break;
			}
		}
	}

	// Begin astar.
	while (!found_route) {
		if (open_list.is_empty()) {
			break; // No path found.
		}

		// Find the last cost transition.
		List<int>::Element *least_cost_transition = nullptr;
		float least_cost = 1e20;

		for (List<int>::Element *E = open_list.front(); E; E = E->next()) {
			float cost = cost_map[in_state_machine->transitions[E->get()].to].distance;
			cost += in_state_machine->states[in_state_machine->transitions[E->get()].to].position.distance_to(target_pos);

			if (cost < least_cost) {
				least_cost_transition = E;
				least_cost = cost;
			}
		}

		StringName transition_prev = in_state_machine->transitions[least_cost_transition->get()].from;
		StringName transition = in_state_machine->transitions[least_cost_transition->get()].to;

		for (int i = 0; i < in_state_machine->transitions.size(); i++) {
			if (in_state_machine->transitions[i].transition->get_advance_mode() == AnimationNodeStateMachineTransition::ADVANCE_MODE_DISABLED) {
				continue;
			}

			if (in_state_machine->transitions[i].from != transition || in_state_machine->transitions[i].to == transition_prev) {
				continue; // Not interested on those.
			}

			float distance = in_state_machine->states[in_state_machine->transitions[i].from].position.distance_to(in_state_machine->states[in_state_machine->transitions[i].to].position);
			distance *= in_state_machine->transitions[i].transition->get_priority();
			distance += cost_map[in_state_machine->transitions[i].from].distance;

			if (cost_map.has(in_state_machine->transitions[i].to)) {
				// Oh this was visited already, can we win the cost?
				if (distance < cost_map[in_state_machine->transitions[i].to].distance) {
					cost_map[in_state_machine->transitions[i].to].distance = distance;
					cost_map[in_state_machine->transitions[i].to].prev = in_state_machine->transitions[i].from;
				}
			} else {
				// Add to open list.
				AStarCost ac;
				ac.prev = in_state_machine->transitions[i].from;
				ac.distance = distance;
				cost_map[in_state_machine->transitions[i].to] = ac;

				open_list.push_back(i);

				if (in_state_machine->transitions[i].to == travel) {
					found_route = true;
					break;
				}
			}
		}

		if (found_route) {
			break;
		}

		open_list.erase(least_cost_transition);
	}

	// Check child grouped state machine.
	if (found_route) {
		// Make path.
		StringName at = travel;
		while (at != current) {
			new_path.push_back(at);
			at = cost_map[at].prev;
		}
		new_path.reverse();

		// Check internal paths of child grouped state machine.
		// For example:
		// [current - End] - [Start - End] - [Start - End] - [Start - target]
		String current_path = current;
		int len = new_path.size() + 1;
		for (int i = 0; i < len; i++) {
			Ref<AnimationNodeStateMachine> anodesm = in_state_machine->find_node_by_path(current_path);
			if (anodesm.is_valid() && anodesm->get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
				Ref<AnimationNodeStateMachinePlayback> playback = in_tree_arg->get(base_path + current_path + "/playback");
				RETURN_VALUE_IF(playback.is_null(), false);
				playback->_set_base_path(base_path + current_path + "/");
				if (in_test_only) {
					playback = playback->duplicate();
				}
				if (i > 0) {
					playback->_start(in_process_state, anodesm.ptr());
				}
				if (i >= new_path.size()) {
					break; // Tracing has been finished, needs to break.
				}
				playback->_travel_main(SCENE_NAME(End));
				if (!playback->_travel(in_process_state, in_tree_arg, anodesm.ptr(), false, in_test_only)) {
					found_route = false;
					break;
				}
			}
			if (i >= new_path.size()) {
				break; // Tracing has been finished, needs to break.
			}
			current_path = new_path[i];
		}
	}

	// Finally, rewrite path if route is found.
	if (found_route) {
		out_path_arg = new_path;
		return true;
	} else {
		return false;
	}
}

AnimationNode::NodeTimeInfo AnimationNodeStateMachinePlayback::process(AnimationNode::ProcessState &in_process_state, AnimationNodeInstance &in_instance, AnimationNodeStateMachine *in_state_machine, const AnimationMixer::PlaybackInfo in_playback_info, bool in_test_only) {
	AnimationNode::NodeTimeInfo nti = _process(in_process_state, in_instance, in_state_machine, in_playback_info, in_test_only);
	start_request = StringName();
	next_request = false;
	stop_request = false;
	reset_request_on_teleport = false;
	return nti;
}

AnimationNode::NodeTimeInfo AnimationNodeStateMachinePlayback::_process(AnimationNode::ProcessState &in_process_state, AnimationNodeInstance &in_instance, AnimationNodeStateMachine *in_state_machine, const AnimationMixer::PlaybackInfo in_playback_info, bool in_test_only) {
	AnimationTree *tree = in_process_state.tree;

	double in_time = in_playback_info.time;
	double in_delta_arg = in_playback_info.delta;
	bool in_seek = in_playback_info.seeked;
	bool in_is_external_seeking = in_playback_info.is_external_seeking;

	// Check seek to 0 (means reset) by parent AnimationNode.
	if (Math::is_zero_approx(in_time) && in_seek && !in_is_external_seeking) {
		if (in_state_machine->state_machine_type != AnimationNodeStateMachine::STATE_MACHINE_TYPE_NESTED || is_end() || !playing) {
			// Restart state machine.
			if (in_state_machine->get_state_machine_type() != AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
				path.clear();
				_clear_path_children(in_process_state, tree, in_state_machine, in_test_only);
			}
			_start(in_process_state, in_state_machine);
			reset_request = true;
		} else {
			// Reset current state.
			reset_request = true;
			teleport_request = true;
		}
	}

	if (stop_request) {
		start_request = StringName();
		travel_request = StringName();
		path.clear();
		playing = false;
		return AnimationNode::NodeTimeInfo();
	}

	if (!playing && start_request != StringName() && travel_request != StringName()) {
		return AnimationNode::NodeTimeInfo();
	}

	// Process start/travel request.
	if (start_request != StringName() || travel_request != StringName()) {
		if (in_state_machine->get_state_machine_type() != AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
			_clear_path_children(in_process_state, tree, in_state_machine, in_test_only);
		}
	}

	if (start_request != StringName()) {
		path.clear();
		String start_target = _validate_path(in_state_machine, start_request);
		Vector<String> start_path = String(start_target).split("/");
		start_request = start_path[0];
		if (start_path.size()) {
			_start_children(tree, in_state_machine, start_target, in_test_only);
		}
		// Teleport to start.
		if (in_state_machine->states.has(start_request)) {
			_start(in_process_state, in_state_machine);
		} else {
			StringName node = start_request;
			RETURN_VALUE_AFTER_ERROR_MSG(AnimationNode::NodeTimeInfo(), "No such node: '" + node + "'");
		}
	}

	if (travel_request != StringName()) {
		// Fix path.
		String travel_target = _validate_path(in_state_machine, travel_request);
		Vector<String> travel_path = travel_target.split("/");
		travel_request = travel_path[0];
		StringName temp_travel_request = travel_request; // For the case that can't travel.
		// Process children.
		Vector<StringName> new_path;
		bool can_travel = _make_travel_path(in_process_state, tree, in_state_machine, travel_path.size() <= 1 ? in_state_machine->is_allow_transition_to_self() : false, new_path, in_test_only);
		if (travel_path.size()) {
			if (can_travel) {
				can_travel = _travel_children(in_process_state, tree, in_state_machine, travel_target, in_state_machine->is_allow_transition_to_self(), travel_path[0] == current, in_test_only);
			} else {
				_start_children(tree, in_state_machine, travel_target, in_test_only);
			}
		}

		// Process to travel.
		if (can_travel) {
			path = new_path;
		} else {
			// Can't travel, then teleport.
			if (in_state_machine->states.has(temp_travel_request)) {
				path.clear();
				if (current != temp_travel_request || reset_request_on_teleport) {
					_set_current(in_process_state, in_state_machine, temp_travel_request);
					reset_request = reset_request_on_teleport;
					teleport_request = true;
				}
			} else {
				RETURN_VALUE_AFTER_ERROR_MSG(AnimationNode::NodeTimeInfo(), "No such node: '" + temp_travel_request + "'");
			}
		}
	}

	AnimationMixer::PlaybackInfo pi = in_playback_info;

	if (teleport_request) {
		teleport_request = false;
		// Clear fading on teleport.
		fading_from = StringName();
		fadeing_from_nti = AnimationNode::NodeTimeInfo();
		fading_pos = 0;
		// Init current length.
		pi.time = 0;
		pi.seeked = true;
		pi.is_external_seeking = false;
		pi.weight = 0;
		AnimationNodeInstance *other_instance = in_instance.get_child_instance_by_path_or_null(current);
		current_nti = in_state_machine->blend_node(in_process_state, in_instance, other_instance, pi, AnimationNode::FILTER_IGNORE, true, true);
		// Don't process first node if not necessary, instead process next node.
		_transition_to_next_recursive(in_process_state, in_instance, tree, in_state_machine, in_delta_arg, in_test_only);
	}

	// Check current node existence.
	if (!in_state_machine->states.has(current)) {
		playing = false; // Current does not exist.
		_set_current(in_process_state, in_state_machine, StringName());
		return AnimationNode::NodeTimeInfo();
	}

	// Special case for grouped state machine Start/End to make priority with parent blend (means don't treat Start and End states as RESET animations).
	bool is_start_of_group = false;
	bool is_end_of_group = false;
	if (!in_state_machine->are_ends_reset() || in_state_machine->get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
		is_start_of_group = fading_from == SCENE_NAME(Start);
		is_end_of_group = current == SCENE_NAME(End);
	}

	// Calc blend amount by cross-fade.
	float fade_blend = 1.0;
	if (fading_time && fading_from != StringName()) {
		if (!in_state_machine->states.has(fading_from)) {
			fading_from = StringName();
		} else {
			if (!in_seek) {
				fading_pos += Math::abs(in_delta_arg);
			}
			fade_blend = MIN(1.0, fading_pos / fading_time);
		}
	}
	if (current_curve.is_valid()) {
		fade_blend = current_curve->sample(fade_blend);
	}
	fade_blend = Math::is_zero_approx(fade_blend) ? CMP_EPSILON : fade_blend;
	if (is_start_of_group) {
		fade_blend = 1.0;
	} else if (is_end_of_group) {
		fade_blend = 0.0;
	}

	// Main process.
	pi = in_playback_info;
	pi.weight = fade_blend;
	if (reset_request) {
		reset_request = false;
		pi.time = 0;
		pi.seeked = true;
	}
	AnimationNodeInstance *other_instance = in_instance.get_child_instance_by_path_or_null(current);
	current_nti = in_state_machine->blend_node(in_process_state, in_instance, other_instance, pi, AnimationNode::FILTER_IGNORE, true, in_test_only); // Blend values must be more than CMP_EPSILON to process discrete keys in edge.

	// Cross-fade process.
	if (fading_from != StringName()) {
		double fade_blend_inv = 1.0 - fade_blend;
		fade_blend_inv = Math::is_zero_approx(fade_blend_inv) ? CMP_EPSILON : fade_blend_inv;
		if (is_start_of_group) {
			fade_blend_inv = 0.0;
		} else if (is_end_of_group) {
			fade_blend_inv = 1.0;
		}

		pi = in_playback_info;
		pi.weight = fade_blend_inv;
		if (_reset_request_for_fading_from) {
			_reset_request_for_fading_from = false;
			pi.time = 0;
			pi.seeked = true;
		}
		AnimationNodeInstance *fading_from_instance = in_instance.get_child_instance_by_path_or_null(fading_from);
		fadeing_from_nti = in_state_machine->blend_node(in_process_state, in_instance, fading_from_instance, pi, AnimationNode::FILTER_IGNORE, true, in_test_only); // Blend values must be more than CMP_EPSILON to process discrete keys in edge.

		if (Animation::is_greater_or_equal_approx(fading_pos, fading_time)) {
			// Finish fading.
			_clear_fading(in_process_state, in_state_machine, fading_from);
		}
	}

	// Find next and see when to transition.
	bool will_end = _transition_to_next_recursive(in_process_state, in_instance, tree, in_state_machine, in_delta_arg, in_test_only) || current == SCENE_NAME(End);

	// Predict remaining time.
	if (will_end || ((in_state_machine->get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_NESTED) && !in_state_machine->has_transition_from(current))) {
		// There is no next transition.
		if (fading_from != StringName()) {
			return Animation::is_greater_approx(current_nti.get_remain(), fadeing_from_nti.get_remain()) ? current_nti : fadeing_from_nti;
		}
		return current_nti;
	}

	if (!is_end()) {
		current_nti.is_infinity = true;
	}

	return current_nti;
}

bool AnimationNodeStateMachinePlayback::_transition_to_next_recursive(AnimationNode::ProcessState &in_process_state, AnimationNodeInstance &in_instance, AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine, double in_delta_arg, bool in_test_only) {
	_reset_request_for_fading_from = false;

	AnimationMixer::PlaybackInfo pi;
	pi.delta = in_delta_arg;
	NextInfo next;
	Vector<StringName> transition_path;
	transition_path.push_back(current);
	while (true) {
		next = _find_next(in_process_state, in_instance, in_tree_arg, in_state_machine);

		if (!_can_transition_to_next(in_process_state, in_tree_arg, in_state_machine, next, in_test_only)) {
			break; // Finish transition.
		}

		if (transition_path.has(next.node)) {
			PRINT_EDITOR_WARNING_ONCE("AnimationNodeStateMachinePlayback: " + base_path + "playback has detected one or more looped transitions in a single frame and aborted to prevent an infinite loop. You may need to check the transition settings.");
			break; // Maybe infinity loop, do nothing more.
		}

		transition_path.push_back(next.node);

		// Setting for fading.
		if (next.xfade) {
			// Time to fade.
			fading_from = current;
			fading_time = next.xfade;
			fading_pos = 0;
		} else {
			if (reset_request) {
				// There is no possibility of processing doubly. Now we can apply reset actually in here.
				pi.time = 0;
				pi.seeked = true;
				pi.is_external_seeking = false;
				pi.weight = 0;
				AnimationNodeInstance *other_instance = in_instance.get_child_instance_by_path_or_null(current);
				in_state_machine->blend_node(in_process_state, in_instance, other_instance, pi, AnimationNode::FILTER_IGNORE, true, in_test_only);
			}
			_clear_fading(in_process_state, in_state_machine, current);
			fading_time = 0;
			fading_pos = 0;
		}

		// If it came from path, remove path.
		if (path.size()) {
			path.remove_at(0);
		}

		// Update current status.
		_set_current(in_process_state, in_state_machine, next.node);
		current_curve = next.curve;

		if (current == SCENE_NAME(End)) {
			break;
		}

		_reset_request_for_fading_from = reset_request; // To avoid processing doubly, it must be reset in the fading process within _process().
		reset_request = next.is_reset;

		fadeing_from_nti = current_nti;

		AnimationNodeInstance *other_instance = in_instance.get_child_instance_by_path_or_null(current);
		if (next.switch_mode == AnimationNodeStateMachineTransition::SWITCH_MODE_SYNC) {
			pi.time = current_nti.position;
			pi.seeked = true;
			pi.is_external_seeking = false;
			pi.weight = 0;
			in_state_machine->blend_node(in_process_state, in_instance, other_instance, pi, AnimationNode::FILTER_IGNORE, true, in_test_only);
		}

		// Just get length to find next recursive.
		pi.time = 0;
		pi.is_external_seeking = false;
		pi.weight = 0;
		pi.seeked = next.is_reset;
		current_nti = in_state_machine->blend_node(in_process_state, in_instance, other_instance, pi, AnimationNode::FILTER_IGNORE, true, true); // Just retrieve remain length, don't process.

		// Fading must be processed.
		if (fading_time) {
			break;
		}
	}

	return next.node == SCENE_NAME(End);
}

bool AnimationNodeStateMachinePlayback::_can_transition_to_next(AnimationNode::ProcessState &in_process_state, AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine, NextInfo in_next, bool in_test_only) {
	if (in_next.node == StringName()) {
		return false;
	}

	if (next_request) {
		// Process request only once.
		next_request = false;
		// Next request must be applied to only deepest state machine.
		Ref<AnimationNodeStateMachine> anodesm = in_state_machine->find_node_by_path(current);
		if (anodesm.is_valid() && anodesm->get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
			Ref<AnimationNodeStateMachinePlayback> playback = in_tree_arg->get(base_path + current + "/playback");
			RETURN_VALUE_IF(playback.is_null(), false);
			playback->_set_base_path(base_path + current + "/");
			if (in_test_only) {
				playback = playback->duplicate();
			}
			playback->_next_main();
			// Then, fading should end.
			_clear_fading(in_process_state, in_state_machine, fading_from);
			fading_pos = 0;
		} else {
			return true;
		}
	}

	if (fading_from != StringName()) {
		return false;
	}

	if (current != SCENE_NAME(Start) && in_next.switch_mode == AnimationNodeStateMachineTransition::SWITCH_MODE_AT_END) {
		return Animation::is_less_or_equal_approx(current_nti.get_remain(in_next.break_loop_at_end), in_next.xfade);
	}
	return true;
}

Ref<AnimationNodeStateMachineTransition> AnimationNodeStateMachinePlayback::_check_group_transition(AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine, const AnimationNodeStateMachine::Transition &in_transition, Ref<AnimationNodeStateMachine> &out_state_machine, bool &out_bypass) const {
	Ref<AnimationNodeStateMachineTransition> temp_transition;
	Ref<AnimationNodeStateMachinePlayback> parent_playback;
	if (out_state_machine->get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
		if (in_transition.from == SCENE_NAME(Start)) {
			parent_playback = _get_parent_playback(in_tree_arg);
			if (parent_playback.is_valid()) {
				out_bypass = true;
				temp_transition = parent_playback->_get_group_start_transition();
			}
		} else if (in_transition.to == SCENE_NAME(End)) {
			parent_playback = _get_parent_playback(in_tree_arg);
			if (parent_playback.is_valid()) {
				temp_transition = parent_playback->_get_group_end_transition();
			}
		}
		if (temp_transition.is_valid()) {
			out_state_machine = _get_parent_state_machine(in_tree_arg);
			return temp_transition;
		}
	}
	return in_transition.transition;
}

AnimationNodeStateMachinePlayback::NextInfo AnimationNodeStateMachinePlayback::_find_next(AnimationNode::ProcessState &in_process_state, AnimationNodeInstance &in_instance, AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine) const {
	NextInfo next;
	if (path.size()) {
		for (int i = 0; i < in_state_machine->transitions.size(); i++) {
			Ref<AnimationNodeStateMachine> anodesm = in_state_machine;
			bool bypass = false;
			Ref<AnimationNodeStateMachineTransition> ref_transition = _check_group_transition(in_tree_arg, in_state_machine, in_state_machine->transitions[i], anodesm, bypass);
			if (ref_transition->get_advance_mode() == AnimationNodeStateMachineTransition::ADVANCE_MODE_DISABLED) {
				continue;
			}
			if (in_state_machine->transitions[i].from == current && in_state_machine->transitions[i].to == path[0]) {
				next.node = path[0];
				next.xfade = ref_transition->get_xfade_time();
				next.curve = ref_transition->get_xfade_curve();
				next.switch_mode = ref_transition->get_switch_mode();
				next.is_reset = ref_transition->is_reset();
				next.break_loop_at_end = ref_transition->is_loop_broken_at_end();
			}
		}
	} else {
		int auto_advance_to = -1;
		float priority_best = 1e20;
		for (int i = 0; i < in_state_machine->transitions.size(); i++) {
			Ref<AnimationNodeStateMachine> anodesm = in_state_machine;
			bool bypass = false;
			Ref<AnimationNodeStateMachineTransition> ref_transition = _check_group_transition(in_tree_arg, in_state_machine, in_state_machine->transitions[i], anodesm, bypass);
			if (ref_transition->get_advance_mode() == AnimationNodeStateMachineTransition::ADVANCE_MODE_DISABLED) {
				continue;
			}
			if (in_state_machine->transitions[i].from == current && (_check_advance_condition(in_process_state, in_instance, anodesm, ref_transition) || bypass)) {
				if (ref_transition->get_priority() <= priority_best) {
					priority_best = ref_transition->get_priority();
					auto_advance_to = i;
				}
			}
		}

		if (auto_advance_to != -1) {
			next.node = in_state_machine->transitions[auto_advance_to].to;
			Ref<AnimationNodeStateMachine> anodesm = in_state_machine;
			bool bypass = false;
			Ref<AnimationNodeStateMachineTransition> ref_transition = _check_group_transition(in_tree_arg, in_state_machine, in_state_machine->transitions[auto_advance_to], anodesm, bypass);
			next.xfade = ref_transition->get_xfade_time();
			next.curve = ref_transition->get_xfade_curve();
			next.switch_mode = ref_transition->get_switch_mode();
			next.is_reset = ref_transition->is_reset();
			next.break_loop_at_end = ref_transition->is_loop_broken_at_end();
		}
	}

	return next;
}

bool AnimationNodeStateMachinePlayback::_check_advance_condition(AnimationNode::ProcessState &in_process_state, AnimationNodeInstance &in_instance, const Ref<AnimationNodeStateMachine> state_machine, const Ref<AnimationNodeStateMachineTransition> transition) const {
	if (transition->get_advance_mode() != AnimationNodeStateMachineTransition::ADVANCE_MODE_AUTO) {
		return false;
	}

	StringName advance_condition_name = transition->get_advance_condition_name();

	if (advance_condition_name != StringName()) {
		// A group transition belongs to the parent machine, but the instance passed in is the group's. Only a named condition reads the instance.
		RETURN_VALUE_IF(in_instance.resource != state_machine, false);
		if (!bool(in_instance.get_parameter(advance_condition_name))) {
			return false;
		}
	}

	if (transition->expression.is_valid()) {
		AnimationTree *tree_base = in_process_state.tree;
		RETURN_VALUE_IF_NULL(tree_base, false);

		EntityPath advance_expression_base_node_path = tree_base->get_advance_expression_base_node();
		Entity *expression_base = tree_base->get_entity_or_null(advance_expression_base_node_path);

		if (expression_base) {
			Ref<Expression> exp = transition->expression;
			bool ret = exp->execute(Array(), expression_base, false, Engine::get_singleton()->is_editor_hint()); // Avoids allowing the user to crash the system with an expression by only allowing const calls.
			if (exp->has_execute_failed() || !ret) {
				return false;
			}
		} else {
			PRINT_WARNING_ONCE("Animation transition has a valid expression, but no expression base node was set on its AnimationTree.");
		}
	}

	return true;
}

void AnimationNodeStateMachinePlayback::clear_path() {
	path.clear();
}

void AnimationNodeStateMachinePlayback::push_path(const StringName &in_state_arg) {
	path.push_back(in_state_arg);
}

void AnimationNodeStateMachinePlayback::_set_base_path(const String &in_base_path) {
	base_path = in_base_path;
}

Ref<AnimationNodeStateMachinePlayback> AnimationNodeStateMachinePlayback::_get_parent_playback(AnimationTree *in_tree_arg) const {
	if (base_path.is_empty()) {
		return Ref<AnimationNodeStateMachinePlayback>();
	}
	Vector<String> split = base_path.split("/");
	RETURN_VALUE_IF_MSG(split.size() < 2, Ref<AnimationNodeStateMachinePlayback>(), "Path is too short.");
	StringName self_path = split[split.size() - 2];
	split.remove_at(split.size() - 2);
	String playback_path = String("/").join(split) + "playback";
	Ref<AnimationNodeStateMachinePlayback> playback = in_tree_arg->get(playback_path);
	if (playback.is_null()) {
		PRINT_ERROR_ONCE("Can't get parent AnimationNodeStateMachinePlayback with path: " + playback_path + ". Maybe there is no Root/Nested AnimationNodeStateMachine in the parent of the Grouped AnimationNodeStateMachine.");
		return Ref<AnimationNodeStateMachinePlayback>();
	}
	if (playback->get_current_node() != self_path) {
		return Ref<AnimationNodeStateMachinePlayback>();
	}
	return playback;
}

Ref<AnimationNodeStateMachine> AnimationNodeStateMachinePlayback::_get_parent_state_machine(AnimationTree *in_tree_arg) const {
	if (base_path.is_empty()) {
		return Ref<AnimationNodeStateMachine>();
	}
	Vector<String> split = base_path.split("/");
	RETURN_VALUE_IF_MSG(split.size() < 3, Ref<AnimationNodeStateMachine>(), "Path is too short.");
	split = split.slice(1, split.size() - 2);
	Ref<AnimationNode> root = in_tree_arg->get_root_animation_node();
	RETURN_VALUE_IF_MSG(root.is_null(), Ref<AnimationNodeStateMachine>(), "There is no root AnimationNode in AnimationTree: " + String(in_tree_arg->get_name()));
	String anodesm_path = String("/").join(split);
	Ref<AnimationNodeStateMachine> anodesm = !anodesm_path.size() ? root : root->find_node_by_path(anodesm_path);
	RETURN_VALUE_IF_MSG(anodesm.is_null(), Ref<AnimationNodeStateMachine>(), "Can't get state machine with path: " + anodesm_path);
	return anodesm;
}

Ref<AnimationNodeStateMachineTransition> AnimationNodeStateMachinePlayback::_get_group_start_transition() const {
	RETURN_VALUE_IF_MSG(group_start_transition.is_null(), Ref<AnimationNodeStateMachineTransition>(), "Group start transition is null.");
	return group_start_transition;
}

Ref<AnimationNodeStateMachineTransition> AnimationNodeStateMachinePlayback::_get_group_end_transition() const {
	RETURN_VALUE_IF_MSG(group_end_transition.is_null(), Ref<AnimationNodeStateMachineTransition>(), "Group end transition is null.");
	return group_end_transition;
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
	default_transition.instantiate();
	default_transition->set_xfade_time(0);
	default_transition->set_reset(true);
	default_transition->set_advance_mode(AnimationNodeStateMachineTransition::ADVANCE_MODE_AUTO);
	default_transition->set_switch_mode(AnimationNodeStateMachineTransition::SWITCH_MODE_IMMEDIATE);
}

///////////////////////////////////////////////////////

void AnimationNodeStateMachine::validate_node(const AnimationTree *in_tree_arg, const StringName &in_path) const {
	AnimationRootNode::validate_node(in_tree_arg, in_path);

	const String playback_path = String(in_path) + String(playback);
	Ref<AnimationNodeStateMachinePlayback> pb = in_tree_arg->get(playback_path);
	if (pb.is_null()) {
		add_validation_error(in_tree_arg, in_path, vformat(RTR("No playback resource set at path: %s."), playback_path));
	}
}

void AnimationNodeStateMachine::get_parameter_list(LocalVector<PropertyInfo> *out_list) const {
	AnimationNode::get_parameter_list(out_list);
	out_list->push_back(PropertyInfo(Variant::OBJECT, playback, PROPERTY_HINT_RESOURCE_TYPE, AnimationNodeStateMachinePlayback::get_static_class_name(), PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_ALWAYS_DUPLICATE)); // Don't store this object in .ores, it always needs to be made as unique object.
	List<StringName> advance_conditions;
	for (int i = 0; i < transitions.size(); i++) {
		StringName ac = transitions[i].transition->get_advance_condition_name();
		if (ac != StringName() && advance_conditions.find(ac) == nullptr) {
			advance_conditions.push_back(ac);
		}
	}

	advance_conditions.sort_custom<StringName::AlphCompare>();
	for (const StringName &E : advance_conditions) {
		out_list->push_back(PropertyInfo(Variant::BOOL, E));
	}
}

Variant AnimationNodeStateMachine::get_parameter_default_value(const StringName &in_parameter) const {
	Variant ret = AnimationNode::get_parameter_default_value(in_parameter);
	if (ret != Variant()) {
		return ret;
	}

	if (in_parameter == playback) {
		Ref<AnimationNodeStateMachinePlayback> p;
		p.instantiate();
		return p;
	} else {
		return false; // Advance condition.
	}
}

bool AnimationNodeStateMachine::is_parameter_read_only(const StringName &in_parameter) const {
	if (AnimationNode::is_parameter_read_only(in_parameter)) {
		return true;
	}

	if (in_parameter == playback) {
		return true;
	}
	return false;
}

void AnimationNodeStateMachine::add_node(const StringName &in_name_arg, Ref<AnimationNode> in_node_arg, const Vector2 &in_position) {
	RETURN_IF(states.has(in_name_arg));
	RETURN_IF(in_node_arg.is_null());
	RETURN_IF(String(in_name_arg).contains_char('/'));

	State state_new;
	state_new.node = in_node_arg;
	state_new.position = in_position;

	states[in_name_arg] = state_new;

	_add_node(in_node_arg);
	emit_changed();
	_tree_changed();
}

void AnimationNodeStateMachine::replace_node(const StringName &in_name_arg, Ref<AnimationNode> in_node_arg) {
	RETURN_IF(states.has(in_name_arg) == false);
	RETURN_IF(in_node_arg.is_null());
	RETURN_IF(String(in_name_arg).contains_char('/'));

	{
		Ref<AnimationNode> node = states[in_name_arg].node;
		if (node.is_valid()) {
			_remove_node(node);
		}
	}

	states[in_name_arg].node = in_node_arg;

	_add_node(in_node_arg);
	emit_changed();
	_tree_changed();
}

void AnimationNodeStateMachine::set_state_machine_type(StateMachineType in_state_machine_type) {
	state_machine_type = in_state_machine_type;
	emit_changed();
	_tree_changed();
	notify_property_list_changed();
}

AnimationNodeStateMachine::StateMachineType AnimationNodeStateMachine::get_state_machine_type() const {
	return state_machine_type;
}

void AnimationNodeStateMachine::set_allow_transition_to_self(bool in_enable) {
	allow_transition_to_self = in_enable;
}

bool AnimationNodeStateMachine::is_allow_transition_to_self() const {
	return allow_transition_to_self;
}

void AnimationNodeStateMachine::set_reset_ends(bool in_enable) {
	reset_ends = in_enable;
}

bool AnimationNodeStateMachine::are_ends_reset() const {
	return reset_ends;
}

bool AnimationNodeStateMachine::can_edit_node(const StringName &in_name_arg) const {
	if (states.has(in_name_arg)) {
		const AnimationNode *anode = states[in_name_arg].node.ptr();
		return !(Object::cast_to<AnimationNodeStartState>(anode) || Object::cast_to<AnimationNodeEndState>(anode));
	}

	return true;
}

Ref<AnimationNode> AnimationNodeStateMachine::get_node(const StringName &in_name_arg) const {
	RETURN_VALUE_IF_EDITOR_MSG(!states.has(in_name_arg), Ref<AnimationNode>(), String(in_name_arg) + " is not found current state.");

	return states[in_name_arg].node;
}

StringName AnimationNodeStateMachine::get_node_name(const Ref<AnimationNode> &in_node_arg) const {
	for (const KeyValue<StringName, State> &E : states) {
		if (E.value.node == in_node_arg) {
			return E.key;
		}
	}

	RETURN_VALUE_AFTER_ERROR(StringName());
}

void AnimationNodeStateMachine::get_child_nodes(LocalVector<ChildNode> *out_child_nodes) {
	Vector<StringName> nodes;

	for (const KeyValue<StringName, State> &E : states) {
		nodes.push_back(E.key);
	}

	nodes.sort_custom<StringName::AlphCompare>();

	for (int i = 0; i < nodes.size(); i++) {
		ChildNode cn;
		cn.name = nodes[i];
		cn.node = states[cn.name].node;
		out_child_nodes->push_back(cn);
	}
}

bool AnimationNodeStateMachine::has_node(const StringName &in_name_arg) const {
	return states.has(in_name_arg);
}

void AnimationNodeStateMachine::remove_node(const StringName &in_name_arg) {
	RETURN_IF(!states.has(in_name_arg));

	if (!can_edit_node(in_name_arg)) {
		return;
	}

	for (int i = 0; i < transitions.size(); i++) {
		if (transitions[i].from == in_name_arg || transitions[i].to == in_name_arg) {
			remove_transition_by_index(i);
			i--;
		}
	}

	{
		Ref<AnimationNode> node = states[in_name_arg].node;
		RETURN_IF(node.is_null());
		_remove_node(node);
	}

	states.erase(in_name_arg);

	emit_signal(CACHED_NAME("animation_node_removed"), get_instance_id(), in_name_arg);
	emit_changed();
	emit_signal(CACHED_NAME("tree_changed"));
}

void AnimationNodeStateMachine::rename_node(const StringName &in_name_arg, const StringName &in_new_name) {
	RETURN_IF(!states.has(in_name_arg));
	RETURN_IF(states.has(in_new_name));
	RETURN_IF(!can_edit_node(in_name_arg));

	states[in_new_name] = states[in_name_arg];
	states.erase(in_name_arg);

	_rename_transitions(in_name_arg, in_new_name);

	emit_signal(CACHED_NAME("animation_node_renamed"), get_instance_id(), in_name_arg, in_new_name);
	emit_changed();
	emit_signal(CACHED_NAME("tree_changed"));
}

void AnimationNodeStateMachine::_rename_transitions(const StringName &in_name_arg, const StringName &in_new_name) {
	if (updating_transitions) {
		return;
	}

	updating_transitions = true;
	for (int i = 0; i < transitions.size(); i++) {
		if (transitions[i].from == in_name_arg) {
			transitions.write[i].from = in_new_name;
		}
		if (transitions[i].to == in_name_arg) {
			transitions.write[i].to = in_new_name;
		}
	}
	updating_transitions = false;
}

LocalVector<StringName> AnimationNodeStateMachine::get_node_list() const {
	LocalVector<StringName> nodes;
	nodes.reserve(states.size());
	for (const KeyValue<StringName, State> &E : states) {
		nodes.push_back(E.key);
	}
	nodes.sort_custom<StringName::AlphCompare>();
	return nodes;
}

TypedArray<StringName> AnimationNodeStateMachine::get_node_list_as_typed_array() const {
	TypedArray<StringName> typed_arr;
	LocalVector<StringName> vec = get_node_list();
	typed_arr.resize(vec.size());
	for (uint32_t i = 0; i < vec.size(); i++) {
		typed_arr[i] = vec[i];
	}
	return typed_arr;
}

bool AnimationNodeStateMachine::has_transition(const StringName &in_from, const StringName &in_to) const {
	for (int i = 0; i < transitions.size(); i++) {
		if (transitions[i].from == in_from && transitions[i].to == in_to) {
			return true;
		}
	}
	return false;
}

bool AnimationNodeStateMachine::has_transition_from(const StringName &in_from) const {
	for (int i = 0; i < transitions.size(); i++) {
		if (transitions[i].from == in_from) {
			return true;
		}
	}
	return false;
}

bool AnimationNodeStateMachine::has_transition_to(const StringName &in_to) const {
	for (int i = 0; i < transitions.size(); i++) {
		if (transitions[i].to == in_to) {
			return true;
		}
	}
	return false;
}

int AnimationNodeStateMachine::find_transition(const StringName &in_from, const StringName &in_to) const {
	for (int i = 0; i < transitions.size(); i++) {
		if (transitions[i].from == in_from && transitions[i].to == in_to) {
			return i;
		}
	}
	return -1;
}

Vector<int> AnimationNodeStateMachine::find_transition_from(const StringName &in_from) const {
	Vector<int> ret;
	for (int i = 0; i < transitions.size(); i++) {
		if (transitions[i].from == in_from) {
			ret.push_back(i);
		}
	}
	return ret;
}

Vector<int> AnimationNodeStateMachine::find_transition_to(const StringName &in_to) const {
	Vector<int> ret;
	for (int i = 0; i < transitions.size(); i++) {
		if (transitions[i].to == in_to) {
			ret.push_back(i);
		}
	}
	return ret;
}

bool AnimationNodeStateMachine::_can_connect(const StringName &in_name_arg) {
	if (states.has(in_name_arg)) {
		return true;
	}

	String node_name = in_name_arg;
	if (node_name.get_slice_count("/") < 2) {
		return false;
	}

	return false;
}

void AnimationNodeStateMachine::add_transition(const StringName &in_from, const StringName &in_to, const Ref<AnimationNodeStateMachineTransition> &in_transition) {
	if (updating_transitions) {
		return;
	}

	RETURN_IF(in_from == SCENE_NAME(End) || in_to == SCENE_NAME(Start));
	RETURN_IF(in_from == in_to);
	RETURN_IF(!_can_connect(in_from));
	RETURN_IF(!_can_connect(in_to));
	RETURN_IF(in_transition.is_null());

	for (int i = 0; i < transitions.size(); i++) {
		RETURN_IF(transitions[i].from == in_from && transitions[i].to == in_to);
	}

	updating_transitions = true;

	Transition tr;
	tr.from = in_from;
	tr.to = in_to;
	tr.transition = in_transition;

	tr.transition->connect("advance_condition_changed", member_callable(this, &AnimationNodeStateMachine::_tree_changed), CONNECT_REFERENCE_COUNTED);

	transitions.push_back(tr);

	updating_transitions = false;
}

Ref<AnimationNodeStateMachineTransition> AnimationNodeStateMachine::get_transition(int in_transition) const {
	RETURN_VALUE_IF_BAD_INDEX(in_transition, transitions.size(), Ref<AnimationNodeStateMachineTransition>());
	return transitions[in_transition].transition;
}

StringName AnimationNodeStateMachine::get_transition_from(int in_transition) const {
	RETURN_VALUE_IF_BAD_INDEX(in_transition, transitions.size(), StringName());
	return transitions[in_transition].from;
}

StringName AnimationNodeStateMachine::get_transition_to(int in_transition) const {
	RETURN_VALUE_IF_BAD_INDEX(in_transition, transitions.size(), StringName());
	return transitions[in_transition].to;
}

bool AnimationNodeStateMachine::is_transition_across_group(int in_transition) const {
	RETURN_VALUE_IF_BAD_INDEX(in_transition, transitions.size(), false);
	if (get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
		if (transitions[in_transition].from == SCENE_NAME(Start) || transitions[in_transition].to == SCENE_NAME(End)) {
			return true;
		}
	}
	return false;
}

int AnimationNodeStateMachine::get_transition_count() const {
	return transitions.size();
}

void AnimationNodeStateMachine::remove_transition(const StringName &in_from, const StringName &in_to) {
	for (int i = 0; i < transitions.size(); i++) {
		if (transitions[i].from == in_from && transitions[i].to == in_to) {
			remove_transition_by_index(i);
			return;
		}
	}
}

void AnimationNodeStateMachine::remove_transition_by_index(const int in_transition) {
	RETURN_IF_BAD_INDEX(in_transition, transitions.size());
	transitions.write[in_transition].transition->disconnect("advance_condition_changed", member_callable(this, &AnimationNodeStateMachine::_tree_changed));
	transitions.remove_at(in_transition);
}

void AnimationNodeStateMachine::_remove_transition(const Ref<AnimationNodeStateMachineTransition> in_transition) {
	for (int i = 0; i < transitions.size(); i++) {
		if (transitions[i].transition == in_transition) {
			remove_transition_by_index(i);
			return;
		}
	}
}

void AnimationNodeStateMachine::set_graph_offset(const Vector2 &in_offset_arg) {
	graph_offset = in_offset_arg;
}

Vector2 AnimationNodeStateMachine::get_graph_offset() const {
	return graph_offset;
}

AnimationNode::NodeTimeInfo AnimationNodeStateMachine::_process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only) {
	Ref<AnimationNodeStateMachinePlayback> playback_new = in_instance.get_parameter(playback);
	RETURN_VALUE_IF(playback_new.is_null(), AnimationNode::NodeTimeInfo());

	playback_new->_set_base_path(in_instance.path);
	playback_new->_set_grouped(state_machine_type == STATE_MACHINE_TYPE_GROUPED);
	if (in_test_only) {
		playback_new = playback_new->duplicate(); // Don't process original when testing.
	}

	return playback_new->process(in_process_state, in_instance, this, in_playback_info, in_test_only);
}

String AnimationNodeStateMachine::get_caption() const {
	return "StateMachine";
}

Ref<AnimationNode> AnimationNodeStateMachine::get_child_by_name(const StringName &in_name_arg) const {
	return get_node(in_name_arg);
}

bool AnimationNodeStateMachine::_set(const StringName &in_name_arg, const Variant &in_value) {
	String prop_name = in_name_arg;
	if (prop_name.begins_with("states/")) {
		String node_name = prop_name.get_slicec('/', 1);
		String what = prop_name.get_slicec('/', 2);

		if (what == "node") {
			Ref<AnimationNode> anode = in_value;
			if (anode.is_valid()) {
				add_node(node_name, in_value);
			}
			return true;
		}

		if (what == "position") {
			if (states.has(node_name)) {
				states[node_name].position = in_value;
			}
			return true;
		}
	} else if (prop_name == "transitions") {
		Array trans = in_value;
		RETURN_VALUE_IF(trans.size() % 3 != 0, false);

		for (int i = 0; i < trans.size(); i += 3) {
			add_transition(trans[i], trans[i + 1], trans[i + 2]);
		}
		return true;
	} else if (prop_name == "graph_offset") {
		set_graph_offset(in_value);
		return true;
	}

	return false;
}

bool AnimationNodeStateMachine::_get(const StringName &in_name_arg, Variant &out_ret) const {
	String prop_name = in_name_arg;
	if (prop_name.begins_with("states/")) {
		String node_name = prop_name.get_slicec('/', 1);
		String what = prop_name.get_slicec('/', 2);

		if (what == "node") {
			if (states.has(node_name) && can_edit_node(node_name)) {
				out_ret = states[node_name].node;
				return true;
			}
		}

		if (what == "position") {
			if (states.has(node_name)) {
				out_ret = states[node_name].position;
				return true;
			}
		}
	} else if (prop_name == "transitions") {
		Array trans;
		for (int i = 0; i < transitions.size(); i++) {
			String from = transitions[i].from;
			String to = transitions[i].to;

			trans.push_back(from);
			trans.push_back(to);
			trans.push_back(transitions[i].transition);
		}

		out_ret = trans;
		return true;
	} else if (prop_name == "graph_offset") {
		out_ret = get_graph_offset();
		return true;
	}

	return false;
}

void AnimationNodeStateMachine::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	LocalVector<StringName> names;
	names.reserve(states.size());
	for (const KeyValue<StringName, State> &E : states) {
		names.push_back(E.key);
	}
	names.sort_custom<StringName::AlphCompare>();

	for (const StringName &prop_name : names) {
		in_list_arg->push_back(PropertyInfo(Variant::OBJECT, "states/" + prop_name + "/node", PROPERTY_HINT_RESOURCE_TYPE, AnimationNode::get_static_class_name(), PROPERTY_USAGE_NO_EDITOR));
		in_list_arg->push_back(PropertyInfo(Variant::VECTOR2, "states/" + prop_name + "/position", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
	}

	in_list_arg->push_back(PropertyInfo(Variant::ARRAY, "transitions", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
	in_list_arg->push_back(PropertyInfo(Variant::VECTOR2, "graph_offset", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
}

void AnimationNodeStateMachine::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name == "allow_transition_to_self" || in_property.name == "reset_ends") {
		if (state_machine_type == STATE_MACHINE_TYPE_GROUPED) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	}
}

void AnimationNodeStateMachine::reset_state() {
	states.clear();
	transitions.clear();
	playback = "playback";
	graph_offset = Vector2();

	Ref<AnimationNodeStartState> s;
	s.instantiate();
	State start;
	start.node = s;
	start.position = Vector2(200, 100);
	states[SCENE_NAME(Start)] = start;

	Ref<AnimationNodeEndState> e;
	e.instantiate();
	State end;
	end.node = e;
	end.position = Vector2(900, 100);
	states[SCENE_NAME(End)] = end;

	emit_changed();
	_tree_changed();
}

void AnimationNodeStateMachine::set_node_position(const StringName &in_name_arg, const Vector2 &in_position) {
	RETURN_IF(!states.has(in_name_arg));
	states[in_name_arg].position = in_position;
}

Vector2 AnimationNodeStateMachine::get_node_position(const StringName &in_name_arg) const {
	RETURN_VALUE_IF(!states.has(in_name_arg), Vector2());
	return states[in_name_arg].position;
}

void AnimationNodeStateMachine::_tree_changed() {
	emit_changed();
	AnimationRootNode::_tree_changed();
}

void AnimationNodeStateMachine::_animation_node_renamed(const ObjectID &in_oid_arg, const String &in_old_name, const String &in_new_name) {
	AnimationRootNode::_animation_node_renamed(in_oid_arg, in_old_name, in_new_name);
}

void AnimationNodeStateMachine::_animation_node_removed(const ObjectID &in_oid_arg, const StringName &in_node_arg) {
	AnimationRootNode::_animation_node_removed(in_oid_arg, in_node_arg);
}

#ifdef TOOLS_ENABLED
void AnimationNodeStateMachine::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String pf = in_function;
	bool add_state_options = false;
	if (in_idx_arg == 0) {
		add_state_options = (pf == "get_node" || pf == "has_node" || pf == "rename_node" || pf == "remove_node" || pf == "replace_node" || pf == "set_node_position" || pf == "get_node_position");
	} else if (in_idx_arg <= 1) {
		add_state_options = (pf == "has_transition" || pf == "add_transition" || pf == "remove_transition");
	}
	if (add_state_options) {
		for (const KeyValue<StringName, State> &E : states) {
			out_options->push_back(String(E.key).quote());
		}
	}
	AnimationRootNode::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif

void AnimationNodeStateMachine::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_node", "name", "node", "position"), &AnimationNodeStateMachine::add_node, DEFVAL(Vector2()));
	ClassRegistry::bind_method(D_METHOD("replace_node", "name", "node"), &AnimationNodeStateMachine::replace_node);
	ClassRegistry::bind_method(D_METHOD("get_node", "name"), &AnimationNodeStateMachine::get_node);
	ClassRegistry::bind_method(D_METHOD("remove_node", "name"), &AnimationNodeStateMachine::remove_node);
	ClassRegistry::bind_method(D_METHOD("rename_node", "name", "new_name"), &AnimationNodeStateMachine::rename_node);
	ClassRegistry::bind_method(D_METHOD("has_node", "name"), &AnimationNodeStateMachine::has_node);
	ClassRegistry::bind_method(D_METHOD("get_node_name", "node"), &AnimationNodeStateMachine::get_node_name);
	ClassRegistry::bind_method(D_METHOD("get_node_list"), &AnimationNodeStateMachine::get_node_list_as_typed_array);

	ClassRegistry::bind_method(D_METHOD("set_node_position", "name", "position"), &AnimationNodeStateMachine::set_node_position);
	ClassRegistry::bind_method(D_METHOD("get_node_position", "name"), &AnimationNodeStateMachine::get_node_position);

	ClassRegistry::bind_method(D_METHOD("has_transition", "from", "to"), &AnimationNodeStateMachine::has_transition);
	ClassRegistry::bind_method(D_METHOD("add_transition", "from", "to", "transition"), &AnimationNodeStateMachine::add_transition);
	ClassRegistry::bind_method(D_METHOD("get_transition", "idx"), &AnimationNodeStateMachine::get_transition);
	ClassRegistry::bind_method(D_METHOD("get_transition_from", "idx"), &AnimationNodeStateMachine::get_transition_from);
	ClassRegistry::bind_method(D_METHOD("get_transition_to", "idx"), &AnimationNodeStateMachine::get_transition_to);
	ClassRegistry::bind_method(D_METHOD("get_transition_count"), &AnimationNodeStateMachine::get_transition_count);
	ClassRegistry::bind_method(D_METHOD("remove_transition_by_index", "idx"), &AnimationNodeStateMachine::remove_transition_by_index);
	ClassRegistry::bind_method(D_METHOD("remove_transition", "from", "to"), &AnimationNodeStateMachine::remove_transition);

	ClassRegistry::bind_method(D_METHOD("set_graph_offset", "offset"), &AnimationNodeStateMachine::set_graph_offset);
	ClassRegistry::bind_method(D_METHOD("get_graph_offset"), &AnimationNodeStateMachine::get_graph_offset);

	ClassRegistry::bind_method(D_METHOD("set_state_machine_type", "state_machine_type"), &AnimationNodeStateMachine::set_state_machine_type);
	ClassRegistry::bind_method(D_METHOD("get_state_machine_type"), &AnimationNodeStateMachine::get_state_machine_type);

	ClassRegistry::bind_method(D_METHOD("set_allow_transition_to_self", "enable"), &AnimationNodeStateMachine::set_allow_transition_to_self);
	ClassRegistry::bind_method(D_METHOD("is_allow_transition_to_self"), &AnimationNodeStateMachine::is_allow_transition_to_self);

	ClassRegistry::bind_method(D_METHOD("set_reset_ends", "enable"), &AnimationNodeStateMachine::set_reset_ends);
	ClassRegistry::bind_method(D_METHOD("are_ends_reset"), &AnimationNodeStateMachine::are_ends_reset);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "state_machine_type", PROPERTY_HINT_ENUM, "Root,Nested,Grouped"), "set_state_machine_type", "get_state_machine_type");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "allow_transition_to_self"), "set_allow_transition_to_self", "is_allow_transition_to_self");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "reset_ends"), "set_reset_ends", "are_ends_reset");

	BIND_ENUM_VALUE(STATE_MACHINE_TYPE_ROOT);
	BIND_ENUM_VALUE(STATE_MACHINE_TYPE_NESTED);
	BIND_ENUM_VALUE(STATE_MACHINE_TYPE_GROUPED);
}

Vector<StringName> AnimationNodeStateMachine::get_nodes_with_transitions_from(const StringName &in_node_arg) const {
	Vector<StringName> result;
	for (const Transition &transition : transitions) {
		if (transition.from == in_node_arg) {
			result.push_back(transition.to);
		}
	}
	return result;
}

Vector<StringName> AnimationNodeStateMachine::get_nodes_with_transitions_to(const StringName &in_node_arg) const {
	Vector<StringName> result;
	for (const Transition &transition : transitions) {
		if (transition.to == in_node_arg) {
			result.push_back(transition.from);
		}
	}
	return result;
}

AnimationNodeStateMachine::AnimationNodeStateMachine() {
	Ref<AnimationNodeStartState> s;
	s.instantiate();
	State start;
	start.node = s;
	start.position = Vector2(200, 100);
	states[SCENE_NAME(Start)] = start;

	Ref<AnimationNodeEndState> e;
	e.instantiate();
	State end;
	end.node = e;
	end.position = Vector2(900, 100);
	states[SCENE_NAME(End)] = end;
}

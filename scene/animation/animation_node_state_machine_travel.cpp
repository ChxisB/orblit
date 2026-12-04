/**************************************************************************/
/*  animation_node_state_machine_travel.cpp                               */

#include "scene/animation/animation_node_state_machine.h"

// The cheapest chain of transitions between two states. Distance on the graph, weighted by priority, stands in for cost.
struct AnimationNodeStateMachinePlayback::Route {
	struct Reached {
		float cost = 0.0;
		StringName prev;
	};

	AnimationNodeStateMachine &machine;
	const StringName from;
	const StringName target;
	HashMap<StringName, Reached> reached;
	// The transitions that first reached each state which is still to be expanded.
	List<int> frontier;

	[[nodiscard]] bool search();
	Vector<StringName> states_in_order();

	bool open_first_steps();
	List<int>::Element *pick_cheapest();
	bool expand(const AnimationNodeStateMachine::Transition &in_via);
};

bool AnimationNodeStateMachinePlayback::Route::search() {
	bool found = open_first_steps();
	while (!found && !frontier.is_empty()) {
		List<int>::Element *cheapest = pick_cheapest();
		if (!cheapest) {
			break; // States placed absurdly far apart leave no step that can be compared.
		}
		found = expand(machine.transitions[cheapest->get()]);
		if (!found) {
			frontier.erase(cheapest);
		}
	}
	return found;
}

bool AnimationNodeStateMachinePlayback::Route::open_first_steps() {
	const Vector2 from_pos = machine.states[from].position;
	for (int i = 0; i < machine.transitions.size(); i++) {
		const AnimationNodeStateMachine::Transition &edge = machine.transitions[i];
		if (edge.from != from || edge.transition->get_advance_mode() == AnimationNodeStateMachineTransition::ADVANCE_MODE_DISABLED) {
			continue;
		}
		frontier.push_back(i);
		float cost = machine.states[edge.to].position.distance_to(from_pos);
		cost *= edge.transition->get_priority();
		reached[edge.to] = { cost, from };
		if (edge.to == target) {
			return true;
		}
	}
	return false;
}

// Cost so far plus the straight distance left.
List<int>::Element *AnimationNodeStateMachinePlayback::Route::pick_cheapest() {
	const Vector2 target_pos = machine.states[target].position;
	List<int>::Element *cheapest = nullptr;
	float cheapest_cost = 1e20;
	for (List<int>::Element *E = frontier.front(); E; E = E->next()) {
		const StringName &state = machine.transitions[E->get()].to;
		float cost = reached[state].cost;
		cost += machine.states[state].position.distance_to(target_pos);
		if (cost < cheapest_cost) {
			cheapest = E;
			cheapest_cost = cost;
		}
	}
	return cheapest;
}

bool AnimationNodeStateMachinePlayback::Route::expand(const AnimationNodeStateMachine::Transition &in_via) {
	for (int i = 0; i < machine.transitions.size(); i++) {
		const AnimationNodeStateMachine::Transition &edge = machine.transitions[i];
		// Only steps that carry on from here, and never straight back.
		if (edge.from != in_via.to || edge.to == in_via.from || edge.transition->get_advance_mode() == AnimationNodeStateMachineTransition::ADVANCE_MODE_DISABLED) {
			continue;
		}

		float cost = machine.states[edge.from].position.distance_to(machine.states[edge.to].position);
		cost *= edge.transition->get_priority();
		cost += reached[edge.from].cost;

		const bool is_new = !reached.has(edge.to);
		if (!is_new && !(cost < reached[edge.to].cost)) {
			continue;
		}
		reached[edge.to] = { cost, edge.from };
		if (!is_new) {
			continue;
		}
		frontier.push_back(i);
		if (edge.to == target) {
			return true;
		}
	}
	return false;
}

Vector<StringName> AnimationNodeStateMachinePlayback::Route::states_in_order() {
	Vector<StringName> order;
	for (StringName at = target; at != from; at = reached[at].prev) {
		order.push_back(at);
	}
	order.reverse();
	return order;
}

Ref<AnimationNodeStateMachinePlayback> AnimationNodeStateMachinePlayback::_child_playback(const Frame &in_frame, const String &in_child, const String &in_base_child) const {
	Ref<AnimationNodeStateMachinePlayback> child = in_frame.process_state.tree->get(base_path + in_child + "/playback");
	if (child.is_valid()) {
		child->_set_base_path(base_path + in_base_child + "/");
		if (in_frame.test_only) {
			child = child->duplicate(); // A test run must not move the real one.
		}
	}
	return child;
}

// A request that ends on a grouped machine means the state its Start leads to.
String AnimationNodeStateMachinePlayback::_validate_path(AnimationNodeStateMachine *in_state_machine, const String &in_path) {
	if (in_state_machine->get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
		return in_path; // Only the machine above can resolve it.
	}
	String target = in_path;
	Ref<AnimationNodeStateMachine> anodesm = in_state_machine->find_node_by_path(target);
	while (_is_group(anodesm)) {
		const Vector<int> indices = anodesm->find_transition_from(SCENE_NAME(Start));
		if (indices.is_empty()) {
			break;
		}
		target = target + "/" + anodesm->get_transition_to(indices[0]);
		anodesm = in_state_machine->find_node_by_path(target);
	}
	return target;
}

bool AnimationNodeStateMachinePlayback::_travel(const Frame &in_frame, bool in_is_allow_transition_to_self) {
	return _make_travel_path(in_frame, in_is_allow_transition_to_self, path);
}

bool AnimationNodeStateMachinePlayback::_make_travel_path(const Frame &in_frame, bool in_is_allow_transition_to_self, Vector<StringName> &out_path_arg) {
	const StringName travel = requests.travel;
	requests.travel = StringName();

	if (!playing) {
		_start(in_frame);
	}

	AnimationNodeStateMachine *in_state_machine = in_frame.machine;
	const StringName current = active.name;
	RETURN_VALUE_IF(!in_state_machine->states.has(travel), false);
	RETURN_VALUE_IF(!in_state_machine->states.has(current), false);

	if (current == travel) {
		return !in_is_allow_transition_to_self;
	}

	Route route{ *in_state_machine, current, travel, {}, {} };
	if (!route.search()) {
		return false;
	}
	const Vector<StringName> new_path = route.states_in_order();
	if (!_enter_groups(in_frame, new_path)) {
		return false;
	}
	out_path_arg = new_path;
	return true;
}

// A route can cross grouped machines, and each one crossed must travel to its own End.
// For example: [current - End] - [Start - End] - [Start - End] - [Start - target]
bool AnimationNodeStateMachinePlayback::_enter_groups(const Frame &in_frame, const Vector<StringName> &in_route) const {
	String at = active.name;
	for (int i = 0; i <= in_route.size(); i++) {
		Ref<AnimationNodeStateMachine> anodesm = in_frame.machine->find_node_by_path(at);
		if (_is_group(anodesm)) {
			Ref<AnimationNodeStateMachinePlayback> playback = _child_playback(in_frame, at, at);
			RETURN_VALUE_IF(playback.is_null(), false);
			const Frame child_frame = { in_frame.process_state, anodesm.ptr(), in_frame.test_only };
			if (i > 0) {
				playback->_start(child_frame);
			}
			if (i < in_route.size()) {
				playback->_travel_main(SCENE_NAME(End));
				if (!playback->_travel(child_frame, false)) {
					return false;
				}
			}
		}
		if (i < in_route.size()) {
			at = in_route[i];
		}
	}
	return true;
}

// Only the top machine drives the levels below it, so a grouped one does nothing here.
void AnimationNodeStateMachinePlayback::_start_children(const Frame &in_frame, const String &in_path) {
	if (in_frame.machine->get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
		return;
	}
	const Vector<String> steps = in_path.split("/");
	if (steps.size() <= 1) {
		return;
	}
	String group_path = steps[0];
	for (int i = 1; i < steps.size(); i++) {
		Ref<AnimationNodeStateMachine> anodesm = in_frame.machine->find_node_by_path(group_path);
		if (anodesm.is_valid() && !_is_group(anodesm)) {
			RETURN_AFTER_ERROR_MSG("Root/Nested AnimationNodeStateMachine can't have path from parent AnimationNodeStateMachine.");
		}
		Ref<AnimationNodeStateMachinePlayback> playback = _child_playback(in_frame, group_path, group_path);
		RETURN_IF(playback.is_null());
		// Only the last level rewinds.
		playback->_start_main(steps[i], i == steps.size() - 1 ? requests.rewind : false);
		group_path += "/" + steps[i];
	}
	requests.rewind = false;
}

// Like _start_children(), only the top machine drives the levels below it.
bool AnimationNodeStateMachinePlayback::_travel_children(const Frame &in_frame, const String &in_path, bool in_is_allow_transition_to_self, bool in_is_parent_same_state) {
	if (in_frame.machine->get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
		return false;
	}
	const Vector<String> steps = in_path.split("/");
	if (steps.size() <= 1) {
		return true;
	}

	Vector<ChildTravel> children;
	bool found_route = true;
	bool keeps_state = in_is_parent_same_state;
	String group_path = steps[0];
	for (int i = 1; i < steps.size(); i++) {
		ChildTravel child;
		child.is_deepest = i == steps.size() - 1;
		child.group_path = group_path;
		child.target = steps[i];
		child.leave_first = !keeps_state;
		child.allow_self = child.is_deepest && in_is_allow_transition_to_self;
		if (!_travel_child(in_frame, child)) {
			return false;
		}
		keeps_state = child.was_at_target;
		found_route &= child.found_route;
		children.push_back(child);
		group_path += "/" + child.target;
	}
	requests.rewind_on_teleport = false;
	_hand_over_routes(children, found_route);
	return found_route;
}

// False when a playback it needs is missing, which abandons the whole travel.
bool AnimationNodeStateMachinePlayback::_travel_child(const Frame &in_frame, ChildTravel &r_child) const {
	Ref<AnimationNodeStateMachine> anodesm = in_frame.machine->find_node_by_path(r_child.group_path);
	if (anodesm.is_valid() && !_is_group(anodesm)) {
		RETURN_VALUE_AFTER_ERROR_MSG(false, "Root/Nested AnimationNodeStateMachine can't have path from parent AnimationNodeStateMachine.");
	}
	Ref<AnimationNodeStateMachinePlayback> playback = _child_playback(in_frame, r_child.group_path, r_child.group_path);
	RETURN_VALUE_IF(playback.is_null(), false);
	r_child.playback = playback;

	const Frame child_frame = { in_frame.process_state, anodesm.ptr(), in_frame.test_only };
	if (!playback->is_playing()) {
		playback->_start(child_frame);
	}
	// Read before a restart moves the child back to its Start.
	r_child.was_at_target = r_child.target == playback->get_current_node();
	if (r_child.leave_first) {
		if (!_leave_groups(in_frame, r_child.group_path, playback->get_current_node(), r_child.found_route)) {
			return false;
		}
		playback->_start(child_frame);
	}

	r_child.rewind = r_child.is_deepest && requests.rewind_on_teleport;
	playback->_travel_main(r_child.target, r_child.rewind);
	if (!playback->_make_travel_path(child_frame, r_child.allow_self, r_child.path)) {
		r_child.path.push_back(r_child.target);
		r_child.found_route = false;
	}
	return true;
}

// Sends every grouped machine nested under `in_state` to its End, before the level above restarts it.
bool AnimationNodeStateMachinePlayback::_leave_groups(const Frame &in_frame, const String &in_group_path, const StringName &in_state, bool &r_found_route) const {
	String child_path = "/" + in_state;
	while (true) {
		Ref<AnimationNodeStateMachine> child_anodesm = in_frame.machine->find_node_by_path(in_group_path + child_path);
		if (!_is_group(child_anodesm)) {
			return true;
		}
		// Rebased to the outer group, not to its own parent.
		Ref<AnimationNodeStateMachinePlayback> child_playback = _child_playback(in_frame, in_group_path + child_path, in_group_path);
		RETURN_VALUE_IF(child_playback.is_null(), false);
		child_playback->_travel_main(SCENE_NAME(End));
		const Frame child_frame = { in_frame.process_state, child_anodesm.ptr(), in_frame.test_only };
		r_found_route &= child_playback->_travel(child_frame, false);
		child_path += "/" + child_playback->get_current_node();
	}
}

// Sub machines only get their routes once every level has found one.
void AnimationNodeStateMachinePlayback::_hand_over_routes(const Vector<ChildTravel> &in_children, bool in_found_route) {
	for (const ChildTravel &child : in_children) {
		if (in_found_route) {
			child.playback->clear_path();
			for (const StringName &state : child.path) {
				child.playback->push_path(state);
			}
			continue;
		}
		child.playback->_travel_main(StringName(), child.rewind); // Clear travel.
		if (child.path.size()) {
			child.playback->_start_main(child.path[child.path.size() - 1], child.rewind);
		}
	}
}

// Drops the pending path of every grouped machine below, and restarts those that are not current.
void AnimationNodeStateMachinePlayback::_clear_path_children(const Frame &in_frame) {
	LocalVector<AnimationNode::ChildNode> child_nodes;
	in_frame.machine->get_child_nodes(&child_nodes);
	for (const AnimationNode::ChildNode &child_node : child_nodes) {
		Ref<AnimationNodeStateMachine> anodesm = child_node.node;
		if (!_is_group(anodesm)) {
			continue;
		}
		Ref<AnimationNodeStateMachinePlayback> playback = _child_playback(in_frame, child_node.name, child_node.name);
		RETURN_IF(playback.is_null());
		const Frame child_frame = { in_frame.process_state, anodesm.ptr(), in_frame.test_only };
		playback->path.clear();
		playback->_clear_path_children(child_frame);
		if (active.name != child_node.name) {
			playback->_start(child_frame);
		}
	}
}

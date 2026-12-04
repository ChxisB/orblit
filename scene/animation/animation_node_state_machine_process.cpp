/**************************************************************************/
/*  animation_node_state_machine_process.cpp                              */

#include "core/config/engine.h"
#include "scene/animation/animation_node_state_machine.h"

AnimationNode::NodeTimeInfo AnimationNodeStateMachinePlayback::process(const Frame &in_frame, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info) {
	const AnimationNode::NodeTimeInfo nti = _process(in_frame, in_instance, in_playback_info);
	// These calls last one step: whatever was not acted on is dropped.
	requests.start = StringName();
	requests.next = false;
	requests.stop = false;
	requests.rewind_on_teleport = false;
	return nti;
}

AnimationNode::NodeTimeInfo AnimationNodeStateMachinePlayback::_process(const Frame &in_frame, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info) {
	_rewind_on_seek(in_frame, in_playback_info);

	if (requests.stop) {
		requests.start = StringName();
		requests.travel = StringName();
		path.clear();
		playing = false;
		return AnimationNode::NodeTimeInfo();
	}
	if (!playing && requests.start != StringName() && requests.travel != StringName()) {
		return AnimationNode::NodeTimeInfo();
	}
	StringName missing;
	if (!_serve_requests(in_frame, missing)) {
		RETURN_VALUE_AFTER_ERROR_MSG(AnimationNode::NodeTimeInfo(), "No such node: '" + missing + "'");
	}
	if (requests.teleport) {
		_teleport(in_frame, in_instance, in_playback_info);
	}
	if (!in_frame.machine->states.has(active.name)) {
		playing = false;
		_set_current(in_frame, StringName());
		return AnimationNode::NodeTimeInfo();
	}

	_blend_states(in_frame, in_instance, in_playback_info);
	const bool will_end = _transition_to_next_recursive(in_frame, in_instance, in_playback_info.delta) || active.name == SCENE_NAME(End);
	return _predict_remaining(in_frame, will_end);
}

// A parent seeking to zero means "start over".
void AnimationNodeStateMachinePlayback::_rewind_on_seek(const Frame &in_frame, const AnimationMixer::PlaybackInfo &in_playback_info) {
	if (!Math::is_zero_approx(in_playback_info.time) || !in_playback_info.seeked || in_playback_info.is_external_seeking) {
		return;
	}
	if (in_frame.machine->state_machine_type != AnimationNodeStateMachine::STATE_MACHINE_TYPE_NESTED || is_end() || !playing) {
		if (in_frame.machine->get_state_machine_type() != AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
			path.clear();
			_clear_path_children(in_frame);
		}
		_start(in_frame);
	} else {
		requests.teleport = true; // A nested machine part way through only rewinds its current state.
	}
	requests.rewind = true;
}

// Applies pending start() and travel() calls. False when one names a state that does not exist.
bool AnimationNodeStateMachinePlayback::_serve_requests(const Frame &in_frame, StringName &out_missing) {
	const bool requested = requests.start != StringName() || requests.travel != StringName();
	// A new request replaces whatever the grouped machines below had planned.
	if (requested && in_frame.machine->get_state_machine_type() != AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED) {
		_clear_path_children(in_frame);
	}
	if (requests.start != StringName() && !_follow_start_request(in_frame)) {
		out_missing = requests.start;
		return false;
	}
	return requests.travel == StringName() || _follow_travel_request(in_frame, out_missing);
}

bool AnimationNodeStateMachinePlayback::_follow_start_request(const Frame &in_frame) {
	path.clear();
	const String start_target = _validate_path(in_frame.machine, requests.start);
	const Vector<String> start_path = start_target.split("/");
	requests.start = start_path[0];
	if (start_path.size()) {
		_start_children(in_frame, start_target);
	}
	if (!in_frame.machine->states.has(requests.start)) {
		return false;
	}
	_start(in_frame);
	return true;
}

bool AnimationNodeStateMachinePlayback::_follow_travel_request(const Frame &in_frame, StringName &out_target) {
	const String travel_target = _validate_path(in_frame.machine, requests.travel);
	const Vector<String> travel_path = travel_target.split("/");
	requests.travel = travel_path[0];
	out_target = requests.travel; // Kept because planning the route consumes the request.

	const bool allow_self = travel_path.size() <= 1 ? in_frame.machine->is_allow_transition_to_self() : false;
	Vector<StringName> new_path;
	bool can_travel = _make_travel_path(in_frame, allow_self, new_path);
	if (travel_path.size()) {
		if (can_travel) {
			can_travel = _travel_children(in_frame, travel_target, in_frame.machine->is_allow_transition_to_self(), travel_path[0] == active.name);
		} else {
			_start_children(in_frame, travel_target);
		}
	}

	if (can_travel) {
		path = new_path;
		return true;
	}
	return _jump_to(in_frame, out_target);
}

// With no route, travel() teleports.
bool AnimationNodeStateMachinePlayback::_jump_to(const Frame &in_frame, const StringName &in_target) {
	if (!in_frame.machine->states.has(in_target)) {
		return false;
	}
	path.clear();
	if (active.name != in_target || requests.rewind_on_teleport) {
		_set_current(in_frame, in_target);
		requests.rewind = requests.rewind_on_teleport;
		requests.teleport = true;
	}
	return true;
}

// A jump has no crossfade. The new state is measured first so the next transition can be chosen in the same step.
void AnimationNodeStateMachinePlayback::_teleport(const Frame &in_frame, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info) {
	requests.teleport = false;
	fade.from = StringName();
	fade.from_timing = AnimationNode::NodeTimeInfo();
	fade.elapsed = 0;

	AnimationMixer::PlaybackInfo pi = in_playback_info;
	pi.time = 0;
	pi.seeked = true;
	pi.is_external_seeking = false;
	pi.weight = 0;
	const Frame probe = { in_frame.process_state, in_frame.machine, true };
	active.timing = _blend_state(probe, in_instance, active.name, pi);
	_transition_to_next_recursive(in_frame, in_instance, in_playback_info.delta);
}

AnimationNode::NodeTimeInfo AnimationNodeStateMachinePlayback::_blend_state(const Frame &in_frame, AnimationNodeInstance &in_instance, const StringName &in_state, const AnimationMixer::PlaybackInfo &in_playback_info) {
	AnimationNodeInstance *child = in_instance.get_child_instance_by_path_or_null(in_state);
	return in_frame.machine->blend_node(in_frame.process_state, in_instance, child, in_playback_info, AnimationNode::FILTER_IGNORE, true, in_frame.test_only);
}

// How far the crossfade has come, as the weight of the state being entered.
float AnimationNodeStateMachinePlayback::_advance_fade(const Frame &in_frame, const AnimationMixer::PlaybackInfo &in_playback_info) {
	float fade_blend = 1.0;
	if (fade.duration && fade.from != StringName()) {
		if (!in_frame.machine->states.has(fade.from)) {
			fade.from = StringName();
		} else {
			if (!in_playback_info.seeked) {
				fade.elapsed += Math::abs(in_playback_info.delta);
			}
			fade_blend = MIN(1.0, fade.elapsed / fade.duration);
		}
	}
	if (active.blend_curve.is_valid()) {
		fade_blend = active.blend_curve->sample(fade_blend);
	}
	// Never exactly zero, so that discrete keys on the edge still play.
	return Math::is_zero_approx(fade_blend) ? CMP_EPSILON : fade_blend;
}

// Plays the current state and the one fading out, at weights that add up to one.
void AnimationNodeStateMachinePlayback::_blend_states(const Frame &in_frame, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info) {
	// Where Start and End are not RESET poses, the parent's blend takes priority over them.
	const bool ends_yield = !in_frame.machine->are_ends_reset() || in_frame.machine->get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_GROUPED;
	const bool from_start = ends_yield && fade.from == SCENE_NAME(Start);
	const bool at_end = ends_yield && active.name == SCENE_NAME(End);

	float fade_blend = _advance_fade(in_frame, in_playback_info);
	if (from_start) {
		fade_blend = 1.0;
	} else if (at_end) {
		fade_blend = 0.0;
	}

	AnimationMixer::PlaybackInfo pi = in_playback_info;
	pi.weight = fade_blend;
	if (requests.rewind) {
		requests.rewind = false;
		pi.time = 0;
		pi.seeked = true;
	}
	active.timing = _blend_state(in_frame, in_instance, active.name, pi);

	if (fade.from == StringName()) {
		return;
	}
	double fade_blend_inv = 1.0 - fade_blend;
	fade_blend_inv = Math::is_zero_approx(fade_blend_inv) ? CMP_EPSILON : fade_blend_inv;
	if (from_start) {
		fade_blend_inv = 0.0;
	} else if (at_end) {
		fade_blend_inv = 1.0;
	}

	pi = in_playback_info;
	pi.weight = fade_blend_inv;
	if (fade.rewind_from) {
		fade.rewind_from = false;
		pi.time = 0;
		pi.seeked = true;
	}
	fade.from_timing = _blend_state(in_frame, in_instance, fade.from, pi);

	if (Animation::is_greater_or_equal_approx(fade.elapsed, fade.duration)) {
		_clear_fading(in_frame, fade.from);
	}
}

// The length stays endless while a transition can still follow, so a parent does not end this node early.
AnimationNode::NodeTimeInfo AnimationNodeStateMachinePlayback::_predict_remaining(const Frame &in_frame, bool in_will_end) {
	const bool is_dead_end = in_frame.machine->get_state_machine_type() == AnimationNodeStateMachine::STATE_MACHINE_TYPE_NESTED && !in_frame.machine->has_transition_from(active.name);
	if (in_will_end || is_dead_end) {
		// While fading, whichever side has longer left counts.
		if (fade.from != StringName() && !Animation::is_greater_approx(active.timing.get_remain(), fade.from_timing.get_remain())) {
			return fade.from_timing;
		}
		return active.timing;
	}

	if (!is_end()) {
		active.timing.is_infinity = true;
	}
	return active.timing;
}

// Follows every transition that is due, stopping at the first one that crossfades. True when it reached End.
bool AnimationNodeStateMachinePlayback::_transition_to_next_recursive(const Frame &in_frame, AnimationNodeInstance &in_instance, double in_delta_arg) {
	fade.rewind_from = false;

	AnimationMixer::PlaybackInfo pi;
	pi.delta = in_delta_arg;
	NextInfo next;
	Vector<StringName> visited;
	visited.push_back(active.name);
	while (true) {
		next = _find_next(in_frame, in_instance);

		if (!_can_transition_to_next(in_frame, next)) {
			break;
		}
		if (visited.has(next.node)) {
			PRINT_EDITOR_WARNING_ONCE("AnimationNodeStateMachinePlayback: " + base_path + "playback has detected one or more looped transitions in a single frame and aborted to prevent an infinite loop. You may need to check the transition settings.");
			break;
		}
		visited.push_back(next.node);

		_leave_current(in_frame, in_instance, next, pi);
		if (path.size()) {
			path.remove_at(0);
		}
		_set_current(in_frame, next.node);
		active.blend_curve = next.curve;
		if (active.name == SCENE_NAME(End)) {
			break;
		}
		_enter_current(in_frame, in_instance, next, pi);

		if (fade.duration) {
			break;
		}
	}

	return next.node == SCENE_NAME(End);
}

// The state being left either keeps playing under a crossfade or is dropped at once.
void AnimationNodeStateMachinePlayback::_leave_current(const Frame &in_frame, AnimationNodeInstance &in_instance, const NextInfo &in_next, AnimationMixer::PlaybackInfo &r_info) {
	if (in_next.xfade) {
		fade.from = active.name;
		fade.duration = in_next.xfade;
		fade.elapsed = 0;
		return;
	}
	if (requests.rewind) {
		// It will not be processed again, so the reset it is owed is applied now.
		r_info.time = 0;
		r_info.seeked = true;
		r_info.is_external_seeking = false;
		r_info.weight = 0;
		_blend_state(in_frame, in_instance, active.name, r_info);
	}
	_clear_fading(in_frame, active.name);
	fade.duration = 0;
	fade.elapsed = 0;
}

void AnimationNodeStateMachinePlayback::_enter_current(const Frame &in_frame, AnimationNodeInstance &in_instance, const NextInfo &in_next, AnimationMixer::PlaybackInfo &r_info) {
	// A rewind still pending belongs to the state now fading, and happens when it is blended.
	fade.rewind_from = requests.rewind;
	requests.rewind = in_next.is_reset;
	fade.from_timing = active.timing;

	if (in_next.switch_mode == AnimationNodeStateMachineTransition::SWITCH_MODE_SYNC) {
		r_info.time = active.timing.position;
		r_info.seeked = true;
		r_info.is_external_seeking = false;
		r_info.weight = 0;
		_blend_state(in_frame, in_instance, active.name, r_info);
	}

	// Only asks for the length, so that the next transition can be judged.
	r_info.time = 0;
	r_info.is_external_seeking = false;
	r_info.weight = 0;
	r_info.seeked = in_next.is_reset;
	const Frame probe = { in_frame.process_state, in_frame.machine, true };
	active.timing = _blend_state(probe, in_instance, active.name, r_info);
}

bool AnimationNodeStateMachinePlayback::_can_transition_to_next(const Frame &in_frame, const NextInfo &in_next) {
	if (in_next.node == StringName()) {
		return false;
	}

	if (requests.next) {
		requests.next = false;
		// next() applies to the deepest machine only.
		Ref<AnimationNodeStateMachine> anodesm = in_frame.machine->find_node_by_path(active.name);
		if (!_is_group(anodesm)) {
			return true;
		}
		Ref<AnimationNodeStateMachinePlayback> playback = _child_playback(in_frame, active.name, active.name);
		RETURN_VALUE_IF(playback.is_null(), false);
		playback->_next_main();
		_clear_fading(in_frame, fade.from);
		fade.elapsed = 0;
	}

	if (fade.from != StringName()) {
		return false;
	}

	if (active.name != SCENE_NAME(Start) && in_next.switch_mode == AnimationNodeStateMachineTransition::SWITCH_MODE_AT_END) {
		return Animation::is_less_or_equal_approx(active.timing.get_remain(in_next.break_loop_at_end), in_next.xfade);
	}
	return true;
}

// travel() follows its path. Otherwise only automatic transitions fire.
AnimationNodeStateMachinePlayback::NextInfo AnimationNodeStateMachinePlayback::_find_next(const Frame &in_frame, AnimationNodeInstance &in_instance) const {
	return path.size() ? _follow_path(in_frame) : _pick_auto(in_frame, in_instance);
}

AnimationNodeStateMachinePlayback::NextInfo AnimationNodeStateMachinePlayback::_follow_path(const Frame &in_frame) const {
	NextInfo next;
	const Vector<AnimationNodeStateMachine::Transition> &edges = in_frame.machine->transitions;
	for (int i = 0; i < edges.size(); i++) {
		Ref<AnimationNodeStateMachine> anodesm = in_frame.machine;
		bool bypass = false;
		const Ref<AnimationNodeStateMachineTransition> settings = _check_group_transition(in_frame.process_state.tree, edges[i], anodesm, bypass);
		if (settings->get_advance_mode() != AnimationNodeStateMachineTransition::ADVANCE_MODE_DISABLED && edges[i].from == active.name && edges[i].to == path[0]) {
			next = _describe_next(path[0], settings);
		}
	}
	return next;
}

// The lowest priority number wins, and later transitions win ties.
AnimationNodeStateMachinePlayback::NextInfo AnimationNodeStateMachinePlayback::_pick_auto(const Frame &in_frame, AnimationNodeInstance &in_instance) const {
	AnimationTree *tree = in_frame.process_state.tree;
	const Vector<AnimationNodeStateMachine::Transition> &edges = in_frame.machine->transitions;
	int best = -1;
	float best_priority = 1e20;
	for (int i = 0; i < edges.size(); i++) {
		Ref<AnimationNodeStateMachine> anodesm = in_frame.machine;
		bool bypass = false;
		const Ref<AnimationNodeStateMachineTransition> settings = _check_group_transition(tree, edges[i], anodesm, bypass);
		if (settings->get_advance_mode() == AnimationNodeStateMachineTransition::ADVANCE_MODE_DISABLED || edges[i].from != active.name) {
			continue;
		}
		if ((_check_advance_condition(in_frame, in_instance, anodesm, settings) || bypass) && settings->get_priority() <= best_priority) {
			best_priority = settings->get_priority();
			best = i;
		}
	}
	if (best == -1) {
		return NextInfo();
	}

	Ref<AnimationNodeStateMachine> anodesm = in_frame.machine;
	bool bypass = false;
	return _describe_next(edges[best].to, _check_group_transition(tree, edges[best], anodesm, bypass));
}

AnimationNodeStateMachinePlayback::NextInfo AnimationNodeStateMachinePlayback::_describe_next(const StringName &in_node, const Ref<AnimationNodeStateMachineTransition> &in_transition) {
	NextInfo next;
	next.node = in_node;
	next.xfade = in_transition->get_xfade_time();
	next.curve = in_transition->get_xfade_curve();
	next.switch_mode = in_transition->get_switch_mode();
	next.is_reset = in_transition->is_reset();
	next.break_loop_at_end = in_transition->is_loop_broken_at_end();
	return next;
}

bool AnimationNodeStateMachinePlayback::_check_advance_condition(const Frame &in_frame, AnimationNodeInstance &in_instance, const Ref<AnimationNodeStateMachine> &state_machine, const Ref<AnimationNodeStateMachineTransition> &transition) const {
	if (transition->get_advance_mode() != AnimationNodeStateMachineTransition::ADVANCE_MODE_AUTO) {
		return false;
	}

	const StringName condition = transition->get_advance_condition_name();
	if (condition != StringName()) {
		// A group transition belongs to the parent machine, but the instance passed in is the group's. Only a named condition reads the instance.
		RETURN_VALUE_IF(in_instance.resource != state_machine, false);
		if (!bool(in_instance.get_parameter(condition))) {
			return false;
		}
	}

	return transition->advance.expression.is_null() || _expression_holds(in_frame.process_state.tree, transition->advance.expression);
}

// False only when the expression runs and says no. Without a base node it cannot run, so it does not block.
bool AnimationNodeStateMachinePlayback::_expression_holds(AnimationTree *tree_base, const Ref<Expression> &in_expression) {
	RETURN_VALUE_IF_NULL(tree_base, false);

	Entity *expression_base = tree_base->get_entity_or_null(tree_base->get_advance_expression_base_node());
	if (!expression_base) {
		PRINT_WARNING_ONCE("Animation transition has a valid expression, but no expression base node was set on its AnimationTree.");
		return true;
	}

	Ref<Expression> exp = in_expression;
	// Only const calls in the editor, so an expression cannot crash it.
	const bool ret = exp->execute(Array(), expression_base, false, Engine::get_singleton()->is_editor_hint());
	return !exp->has_execute_failed() && ret;
}

// Inside a grouped machine, the steps out of Start and into End take the parent's settings and belong to its machine.
Ref<AnimationNodeStateMachineTransition> AnimationNodeStateMachinePlayback::_check_group_transition(AnimationTree *in_tree_arg, const AnimationNodeStateMachine::Transition &in_transition, Ref<AnimationNodeStateMachine> &out_state_machine, bool &out_bypass) const {
	if (!_is_group(out_state_machine)) {
		return in_transition.transition;
	}

	Ref<AnimationNodeStateMachineTransition> borrowed;
	if (in_transition.from == SCENE_NAME(Start)) {
		const Ref<AnimationNodeStateMachinePlayback> parent = _get_parent_playback(in_tree_arg);
		if (parent.is_valid()) {
			out_bypass = true;
			borrowed = parent->_get_group_start_transition();
		}
	} else if (in_transition.to == SCENE_NAME(End)) {
		const Ref<AnimationNodeStateMachinePlayback> parent = _get_parent_playback(in_tree_arg);
		if (parent.is_valid()) {
			borrowed = parent->_get_group_end_transition();
		}
	}

	if (borrowed.is_null()) {
		return in_transition.transition;
	}
	out_state_machine = _get_parent_state_machine(in_tree_arg);
	return borrowed;
}

// Null unless the machine above is currently playing this grouped one.
Ref<AnimationNodeStateMachinePlayback> AnimationNodeStateMachinePlayback::_get_parent_playback(AnimationTree *in_tree_arg) const {
	if (base_path.is_empty()) {
		return Ref<AnimationNodeStateMachinePlayback>();
	}
	// The base path ends in "<self>/", so the parent's is the same without that name.
	Vector<String> split = base_path.split("/");
	RETURN_VALUE_IF_MSG(split.size() < 2, Ref<AnimationNodeStateMachinePlayback>(), "Path is too short.");
	const StringName self_name = split[split.size() - 2];
	split.remove_at(split.size() - 2);
	const String playback_path = String("/").join(split) + "playback";

	const Ref<AnimationNodeStateMachinePlayback> parent = in_tree_arg->get(playback_path);
	if (parent.is_null()) {
		PRINT_ERROR_ONCE("Can't get parent AnimationNodeStateMachinePlayback with path: " + playback_path + ". Maybe there is no Root/Nested AnimationNodeStateMachine in the parent of the Grouped AnimationNodeStateMachine.");
		return Ref<AnimationNodeStateMachinePlayback>();
	}
	return parent->get_current_node() == self_name ? parent : Ref<AnimationNodeStateMachinePlayback>();
}

Ref<AnimationNodeStateMachine> AnimationNodeStateMachinePlayback::_get_parent_state_machine(AnimationTree *in_tree_arg) const {
	if (base_path.is_empty()) {
		return Ref<AnimationNodeStateMachine>();
	}
	Vector<String> split = base_path.split("/");
	RETURN_VALUE_IF_MSG(split.size() < 3, Ref<AnimationNodeStateMachine>(), "Path is too short.");
	// Drops the leading "parameters" and the trailing name of this machine.
	split = split.slice(1, split.size() - 2);
	const Ref<AnimationNode> root = in_tree_arg->get_root_animation_node();
	RETURN_VALUE_IF_MSG(root.is_null(), Ref<AnimationNodeStateMachine>(), "There is no root AnimationNode in AnimationTree: " + String(in_tree_arg->get_name()));

	const String anodesm_path = String("/").join(split);
	const Ref<AnimationNodeStateMachine> anodesm = anodesm_path.is_empty() ? root : root->find_node_by_path(anodesm_path);
	RETURN_VALUE_IF_MSG(anodesm.is_null(), Ref<AnimationNodeStateMachine>(), "Can't get state machine with path: " + anodesm_path);
	return anodesm;
}

Ref<AnimationNodeStateMachineTransition> AnimationNodeStateMachinePlayback::_get_group_start_transition() const {
	const Ref<AnimationNodeStateMachineTransition> &group_start_transition = active.entry;
	RETURN_VALUE_IF_MSG(group_start_transition.is_null(), Ref<AnimationNodeStateMachineTransition>(), "Group start transition is null.");
	return group_start_transition;
}

Ref<AnimationNodeStateMachineTransition> AnimationNodeStateMachinePlayback::_get_group_end_transition() const {
	const Ref<AnimationNodeStateMachineTransition> &group_end_transition = active.exit;
	RETURN_VALUE_IF_MSG(group_end_transition.is_null(), Ref<AnimationNodeStateMachineTransition>(), "Group end transition is null.");
	return group_end_transition;
}

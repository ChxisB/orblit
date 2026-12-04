/**************************************************************************/
/*  animation_node_state_machine.cpp                                      */

#include "animation_node_state_machine.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

void AnimationNodeStateMachine::validate_node(const AnimationTree *in_tree_arg, const StringName &in_path) const {
	AnimationRootNode::validate_node(in_tree_arg, in_path);

	const String playback_path = String(in_path) + String(playback);
	const Ref<AnimationNodeStateMachinePlayback> pb = in_tree_arg->get(playback_path);
	if (pb.is_null()) {
		add_validation_error(in_tree_arg, in_path, vformat(RTR("No playback resource set at path: %s."), playback_path));
	}
}

void AnimationNodeStateMachine::get_parameter_list(LocalVector<PropertyInfo> *out_list) const {
	AnimationNode::get_parameter_list(out_list);
	out_list->push_back(PropertyInfo(Variant::OBJECT, playback, PROPERTY_HINT_RESOURCE_TYPE, AnimationNodeStateMachinePlayback::get_static_class_name(), PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_ALWAYS_DUPLICATE)); // Don't store this object in .ores, it always needs to be made as unique object.

	// One flag for each condition name, however many transitions share it.
	List<StringName> conditions;
	for (const Transition &edge : transitions) {
		const StringName condition = edge.transition->get_advance_condition_name();
		if (condition != StringName() && !conditions.find(condition)) {
			conditions.push_back(condition);
		}
	}
	conditions.sort_custom<StringName::AlphCompare>();
	for (const StringName &condition : conditions) {
		out_list->push_back(PropertyInfo(Variant::BOOL, condition));
	}
}

Variant AnimationNodeStateMachine::get_parameter_default_value(const StringName &in_parameter) const {
	const Variant inherited = AnimationNode::get_parameter_default_value(in_parameter);
	if (inherited != Variant()) {
		return inherited;
	}
	if (in_parameter != playback) {
		return false; // Advance condition.
	}
	Ref<AnimationNodeStateMachinePlayback> fresh;
	fresh.instantiate();
	return fresh;
}

bool AnimationNodeStateMachine::is_parameter_read_only(const StringName &in_parameter) const {
	return AnimationNode::is_parameter_read_only(in_parameter) || in_parameter == playback;
}

void AnimationNodeStateMachine::add_node(const StringName &in_name_arg, Ref<AnimationNode> in_node_arg, const Vector2 &in_position) {
	RETURN_IF(states.has(in_name_arg));
	RETURN_IF(in_node_arg.is_null());
	// Paths through nested machines are split on the slash.
	RETURN_IF(String(in_name_arg).contains_char('/'));

	states[in_name_arg] = { in_node_arg, in_position };

	_add_node(in_node_arg);
	_announce_change();
}

void AnimationNodeStateMachine::replace_node(const StringName &in_name_arg, Ref<AnimationNode> in_node_arg) {
	RETURN_IF(states.has(in_name_arg) == false);
	RETURN_IF(in_node_arg.is_null());
	RETURN_IF(String(in_name_arg).contains_char('/'));

	{
		const Ref<AnimationNode> previous = states[in_name_arg].node;
		if (previous.is_valid()) {
			_remove_node(previous);
		}
	}
	states[in_name_arg].node = in_node_arg;

	_add_node(in_node_arg);
	_announce_change();
}

void AnimationNodeStateMachine::_announce_change() {
	emit_changed();
	_tree_changed();
}

void AnimationNodeStateMachine::set_state_machine_type(StateMachineType in_state_machine_type) {
	state_machine_type = in_state_machine_type;
	_announce_change();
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

// Start and End belong to the machine, so they cannot be renamed or removed.
bool AnimationNodeStateMachine::can_edit_node(const StringName &in_name_arg) const {
	const State *state = states.getptr(in_name_arg);
	if (!state) {
		return true;
	}
	const AnimationNode *anode = state->node.ptr();
	return !(Object::cast_to<AnimationNodeStartState>(anode) || Object::cast_to<AnimationNodeEndState>(anode));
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
	for (const StringName &state_name : get_node_list()) {
		ChildNode child;
		child.name = state_name;
		child.node = states[state_name].node;
		out_child_nodes->push_back(child);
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

	// Backwards, so that a removal does not move the ones still to check.
	for (int i = transitions.size() - 1; i >= 0; i--) {
		if (transitions[i].from == in_name_arg || transitions[i].to == in_name_arg) {
			remove_transition_by_index(i);
		}
	}

	{
		const Ref<AnimationNode> node = states[in_name_arg].node;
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
	for (Transition &edge : transitions) {
		if (edge.from == in_name_arg) {
			edge.from = in_new_name;
		}
		if (edge.to == in_name_arg) {
			edge.to = in_new_name;
		}
	}
	updating_transitions = false;
}

LocalVector<StringName> AnimationNodeStateMachine::get_node_list() const {
	LocalVector<StringName> names;
	names.reserve(states.size());
	for (const KeyValue<StringName, State> &E : states) {
		names.push_back(E.key);
	}
	// Alphabetical, so that saved files do not depend on insertion order.
	names.sort_custom<StringName::AlphCompare>();
	return names;
}

TypedArray<StringName> AnimationNodeStateMachine::get_node_list_as_typed_array() const {
	TypedArray<StringName> result;
	for (const StringName &state_name : get_node_list()) {
		result.push_back(state_name);
	}
	return result;
}

bool AnimationNodeStateMachine::has_transition(const StringName &in_from, const StringName &in_to) const {
	return find_transition(in_from, in_to) != -1;
}

bool AnimationNodeStateMachine::has_transition_from(const StringName &in_from) const {
	for (const Transition &edge : transitions) {
		if (edge.from == in_from) {
			return true;
		}
	}
	return false;
}

bool AnimationNodeStateMachine::has_transition_to(const StringName &in_to) const {
	for (const Transition &edge : transitions) {
		if (edge.to == in_to) {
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
	Vector<int> found;
	for (int i = 0; i < transitions.size(); i++) {
		if (transitions[i].from == in_from) {
			found.push_back(i);
		}
	}
	return found;
}

Vector<int> AnimationNodeStateMachine::find_transition_to(const StringName &in_to) const {
	Vector<int> found;
	for (int i = 0; i < transitions.size(); i++) {
		if (transitions[i].to == in_to) {
			found.push_back(i);
		}
	}
	return found;
}

bool AnimationNodeStateMachine::_can_connect(const StringName &in_name_arg) const {
	return states.has(in_name_arg);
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
	// A new condition name changes the tree's parameters.
	in_transition->connect("advance_condition_changed", member_callable(this, &AnimationNodeStateMachine::_tree_changed), CONNECT_REFERENCE_COUNTED);
	transitions.push_back({ in_from, in_to, in_transition });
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
	return state_machine_type == STATE_MACHINE_TYPE_GROUPED && (transitions[in_transition].from == SCENE_NAME(Start) || transitions[in_transition].to == SCENE_NAME(End));
}

int AnimationNodeStateMachine::get_transition_count() const {
	return transitions.size();
}

void AnimationNodeStateMachine::remove_transition(const StringName &in_from, const StringName &in_to) {
	const int index = find_transition(in_from, in_to);
	if (index != -1) {
		remove_transition_by_index(index);
	}
}

void AnimationNodeStateMachine::remove_transition_by_index(const int in_transition) {
	RETURN_IF_BAD_INDEX(in_transition, transitions.size());
	transitions.write[in_transition].transition->disconnect("advance_condition_changed", member_callable(this, &AnimationNodeStateMachine::_tree_changed));
	transitions.remove_at(in_transition);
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

	return playback_new->process({ in_process_state, this, in_test_only }, in_instance, in_playback_info);
}

String AnimationNodeStateMachine::get_caption() const {
	return "StateMachine";
}

Ref<AnimationNode> AnimationNodeStateMachine::get_child_by_name(const StringName &in_name_arg) const {
	return get_node(in_name_arg);
}

// The graph is saved as "states/<name>/node", "states/<name>/position", "transitions" and "graph_offset".
bool AnimationNodeStateMachine::_set(const StringName &in_name_arg, const Variant &in_value) {
	const String prop_name = in_name_arg;
	if (prop_name.begins_with("states/")) {
		return _set_state_property(prop_name.get_slicec('/', 1), prop_name.get_slicec('/', 2), in_value);
	}
	if (prop_name == "transitions") {
		return _set_transition_list(in_value);
	}
	if (prop_name == "graph_offset") {
		set_graph_offset(in_value);
		return true;
	}
	return false;
}

bool AnimationNodeStateMachine::_set_state_property(const StringName &in_state, const String &in_what, const Variant &in_value) {
	if (in_what == "node") {
		const Ref<AnimationNode> anode = in_value;
		if (anode.is_valid()) { // Start and End are saved without a node.
			add_node(in_state, anode);
		}
		return true;
	}
	if (in_what == "position") {
		State *state = states.getptr(in_state);
		if (state) {
			state->position = in_value;
		}
		return true;
	}
	return false;
}

// Three entries per transition: from, to, settings.
bool AnimationNodeStateMachine::_set_transition_list(const Array &trans) {
	RETURN_VALUE_IF(trans.size() % 3 != 0, false);

	for (int i = 0; i < trans.size(); i += 3) {
		add_transition(trans[i], trans[i + 1], trans[i + 2]);
	}
	return true;
}

bool AnimationNodeStateMachine::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const String prop_name = in_name_arg;
	if (prop_name.begins_with("states/")) {
		return _get_state_property(prop_name.get_slicec('/', 1), prop_name.get_slicec('/', 2), out_ret);
	}
	if (prop_name == "transitions") {
		out_ret = _get_transition_list();
		return true;
	}
	if (prop_name == "graph_offset") {
		out_ret = get_graph_offset();
		return true;
	}
	return false;
}

bool AnimationNodeStateMachine::_get_state_property(const StringName &in_state, const String &in_what, Variant &out_ret) const {
	const State *state = states.getptr(in_state);
	if (!state) {
		return false;
	}
	if (in_what == "node" && can_edit_node(in_state)) {
		out_ret = state->node;
		return true;
	}
	if (in_what == "position") {
		out_ret = state->position;
		return true;
	}
	return false;
}

Array AnimationNodeStateMachine::_get_transition_list() const {
	Array list;
	for (const Transition &edge : transitions) {
		list.push_back(String(edge.from));
		list.push_back(String(edge.to));
		list.push_back(edge.transition);
	}
	return list;
}

void AnimationNodeStateMachine::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	for (const StringName &state_name : get_node_list()) {
		in_list_arg->push_back(PropertyInfo(Variant::OBJECT, "states/" + state_name + "/node", PROPERTY_HINT_RESOURCE_TYPE, AnimationNode::get_static_class_name(), PROPERTY_USAGE_NO_EDITOR));
		in_list_arg->push_back(PropertyInfo(Variant::VECTOR2, "states/" + state_name + "/position", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
	}

	in_list_arg->push_back(PropertyInfo(Variant::ARRAY, "transitions", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
	in_list_arg->push_back(PropertyInfo(Variant::VECTOR2, "graph_offset", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
}

void AnimationNodeStateMachine::_validate_property(PropertyInfo &in_property) const {
	// A grouped machine takes both from its parent.
	const bool is_hidden = state_machine_type == STATE_MACHINE_TYPE_GROUPED && (in_property.name == "allow_transition_to_self" || in_property.name == "reset_ends");
	if (is_hidden) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void AnimationNodeStateMachine::reset_state() {
	states.clear();
	transitions.clear();
	playback = "playback";
	graph_offset = Vector2();
	_add_ends();
	_announce_change();
}

void AnimationNodeStateMachine::_add_ends() {
	Ref<AnimationNodeStartState> start_node;
	start_node.instantiate();
	states[SCENE_NAME(Start)] = { start_node, Vector2(200, 100) };

	Ref<AnimationNodeEndState> end_node;
	end_node.instantiate();
	states[SCENE_NAME(End)] = { end_node, Vector2(900, 100) };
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

#ifdef TOOLS_ENABLED
void AnimationNodeStateMachine::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String pf = in_function;
	// The methods whose first, or second, argument names a state.
	const bool takes_one_name = pf == "get_node" || pf == "has_node" || pf == "rename_node" || pf == "remove_node" || pf == "replace_node" || pf == "set_node_position" || pf == "get_node_position";
	const bool takes_two_names = pf == "has_transition" || pf == "add_transition" || pf == "remove_transition";
	if ((in_idx_arg == 0 && takes_one_name) || (in_idx_arg != 0 && in_idx_arg <= 1 && takes_two_names)) {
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
	Vector<StringName> targets;
	for (const Transition &edge : transitions) {
		if (edge.from == in_node_arg) {
			targets.push_back(edge.to);
		}
	}
	return targets;
}

Vector<StringName> AnimationNodeStateMachine::get_nodes_with_transitions_to(const StringName &in_node_arg) const {
	Vector<StringName> sources;
	for (const Transition &edge : transitions) {
		if (edge.to == in_node_arg) {
			sources.push_back(edge.from);
		}
	}
	return sources;
}

AnimationNodeStateMachine::AnimationNodeStateMachine() {
	_add_ends();
}
